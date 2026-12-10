#include "prusa_slicer_setup.hpp"
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <miniz.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cwctype>
#include <fstream>
#include <functional>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace ms {
namespace {
constexpr std::uint64_t MaxDownloadBytes=1024ull*1024ull*1024ull;
constexpr std::uint64_t MaxExpandedBytes=2ull*1024ull*1024ull*1024ull;
constexpr mz_uint MaxArchiveEntries=50000;

class HttpHandle {
public:
    explicit HttpHandle(HINTERNET handle=nullptr):handle_(handle) {}
    ~HttpHandle() { if(handle_) WinHttpCloseHandle(handle_); }
    HttpHandle(const HttpHandle&)=delete;
    HttpHandle& operator=(const HttpHandle&)=delete;
    HINTERNET get() const { return handle_; }
private:
    HINTERNET handle_{};
};

std::wstring widenAscii(std::string_view value) {
    return std::wstring(value.begin(),value.end());
}

void checkCancelled(const std::atomic_bool& cancel) {
    if(cancel.load()) throw std::runtime_error("PrusaSlicer setup was cancelled.");
}

void getHttps(const std::string& host,const std::string& path,const std::atomic_bool& cancel,
              std::uint64_t maxBytes,const std::function<void(std::uint64_t)>& onStart,
              const std::function<void(const unsigned char*,DWORD)>& onData) {
    HttpHandle session(WinHttpOpen(L"MaxSliceNative/2.0.3",WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                   WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    if(!session.get()) throw std::runtime_error("Could not initialize HTTPS for the PrusaSlicer download.");
    if(!WinHttpSetTimeouts(session.get(),15000,15000,15000,15000))
        throw std::runtime_error("Could not configure HTTPS timeouts for the PrusaSlicer download.");
    HttpHandle connection(WinHttpConnect(session.get(),widenAscii(host).c_str(),INTERNET_DEFAULT_HTTPS_PORT,0));
    if(!connection.get()) throw std::runtime_error("Could not connect to the official PrusaSlicer release host.");
    HttpHandle request(WinHttpOpenRequest(connection.get(),L"GET",widenAscii(path).c_str(),nullptr,
                                          WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE));
    if(!request.get()) throw std::runtime_error("Could not create the PrusaSlicer HTTPS request.");
    const wchar_t headers[]=L"Accept: application/vnd.github+json\r\n";
    if(!WinHttpSendRequest(request.get(),headers,static_cast<DWORD>(-1L),WINHTTP_NO_REQUEST_DATA,0,0,0)||
       !WinHttpReceiveResponse(request.get(),nullptr))
        throw std::runtime_error("The official PrusaSlicer release request failed (WinHTTP "+std::to_string(GetLastError())+").");

    DWORD statusCode=0,statusSize=sizeof(statusCode);
    if(!WinHttpQueryHeaders(request.get(),WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
                           WINHTTP_HEADER_NAME_BY_INDEX,&statusCode,&statusSize,WINHTTP_NO_HEADER_INDEX))
        throw std::runtime_error("Could not read the PrusaSlicer download HTTP status.");
    if(statusCode!=HTTP_STATUS_OK)
        throw std::runtime_error("The PrusaSlicer release server returned HTTP "+std::to_string(statusCode)+".");

    std::uint64_t contentLength=0;
    DWORD lengthSize=sizeof(DWORD),length32=0;
    if(WinHttpQueryHeaders(request.get(),WINHTTP_QUERY_CONTENT_LENGTH|WINHTTP_QUERY_FLAG_NUMBER,
                           WINHTTP_HEADER_NAME_BY_INDEX,&length32,&lengthSize,WINHTTP_NO_HEADER_INDEX))
        contentLength=length32;
    if(contentLength>maxBytes) throw std::runtime_error("The PrusaSlicer release download exceeds the 1 GiB safety limit.");
    onStart(contentLength);

    std::array<unsigned char,64*1024> buffer{};
    std::uint64_t receivedTotal=0;
    for(;;) {
        checkCancelled(cancel);
        DWORD received=0;
        if(!WinHttpReadData(request.get(),buffer.data(),static_cast<DWORD>(buffer.size()),&received))
            throw std::runtime_error("The PrusaSlicer download was interrupted (WinHTTP "+std::to_string(GetLastError())+").");
        if(received==0) break;
        receivedTotal+=received;
        if(receivedTotal>maxBytes) throw std::runtime_error("The PrusaSlicer release download exceeded the 1 GiB safety limit.");
        onData(buffer.data(),received);
    }
    if(contentLength&&receivedTotal!=contentLength)
        throw std::runtime_error("The PrusaSlicer download ended before all expected bytes arrived.");
}

std::string jsonStringField(std::string_view object,const std::string& field) {
    const std::string key="\""+field+"\"";
    auto position=object.find(key);
    if(position==std::string_view::npos) return {};
    position+=key.size();
    while(position<object.size()&&std::isspace(static_cast<unsigned char>(object[position]))) ++position;
    if(position>=object.size()||object[position++]!=':') return {};
    while(position<object.size()&&std::isspace(static_cast<unsigned char>(object[position]))) ++position;
    if(position>=object.size()||object[position++]!='"') return {};

    std::string value;
    while(position<object.size()) {
        const char c=object[position++];
        if(c=='"') return value;
        if(c!='\\') {
            value.push_back(c);
            continue;
        }
        if(position>=object.size()) return {};
        const char escaped=object[position++];
        switch(escaped) {
            case '"': value.push_back('"'); break;
            case '\\': value.push_back('\\'); break;
            case '/': value.push_back('/'); break;
            case 'b': value.push_back('\b'); break;
            case 'f': value.push_back('\f'); break;
            case 'n': value.push_back('\n'); break;
            case 'r': value.push_back('\r'); break;
            case 't': value.push_back('\t'); break;
            default: throw std::runtime_error("The GitHub release metadata contains an unsupported JSON escape.");
        }
    }
    return {};
}

std::size_t findJsonObjectEnd(std::string_view json,std::size_t start) {
    std::size_t depth=0;
    bool inString=false,escaped=false;
    for(std::size_t i=start;i<json.size();++i) {
        const char c=json[i];
        if(inString) {
            if(escaped) escaped=false;
            else if(c=='\\') escaped=true;
            else if(c=='"') inString=false;
            continue;
        }
        if(c=='"') inString=true;
        else if(c=='{') ++depth;
        else if(c=='}'&&--depth==0) return i;
    }
    throw std::runtime_error("The GitHub release metadata contains an incomplete asset entry.");
}

std::size_t findJsonArrayEnd(std::string_view json,std::size_t start) {
    std::size_t depth=0;
    bool inString=false,escaped=false;
    for(std::size_t i=start;i<json.size();++i) {
        const char c=json[i];
        if(inString) {
            if(escaped) escaped=false;
            else if(c=='\\') escaped=true;
            else if(c=='"') inString=false;
            continue;
        }
        if(c=='"') inString=true;
        else if(c=='[') ++depth;
        else if(c==']'&&--depth==0) return i;
    }
    throw std::runtime_error("The GitHub release asset list is incomplete.");
}

struct ReleaseAsset {
    std::string tag;
    std::string name;
    std::string url;
    std::string sha256;
};

ReleaseAsset findLatestWindowsZip(const std::string& json) {
    ReleaseAsset result;
    result.tag=jsonStringField(json,"tag_name");
    const auto assetsKey=json.find("\"assets\"");
    const auto arrayStart=assetsKey==std::string::npos?std::string::npos:json.find('[',assetsKey);
    if(result.tag.empty()||arrayStart==std::string::npos)
        throw std::runtime_error("The GitHub response did not contain a PrusaSlicer release and asset list.");
    const auto arrayEnd=findJsonArrayEnd(json,arrayStart);

    for(std::size_t cursor=arrayStart+1;cursor<arrayEnd;) {
        while(cursor<arrayEnd&&(std::isspace(static_cast<unsigned char>(json[cursor]))||json[cursor]==',')) ++cursor;
        if(cursor>=arrayEnd) break;
        if(json[cursor]!='{') throw std::runtime_error("The GitHub release asset list has an unexpected format.");
        const auto end=findJsonObjectEnd(json,cursor);
        const std::string_view asset(json.data()+cursor,end-cursor+1);
        const auto name=jsonStringField(asset,"name");
        if(name.rfind("PrusaSlicer-",0)==0&&name.size()>4&&name.substr(name.size()-4)==".zip") {
            result.name=name;
            result.url=jsonStringField(asset,"browser_download_url");
            const auto digest=jsonStringField(asset,"digest");
            constexpr std::string_view prefix="sha256:";
            if(digest.rfind(prefix,0)==0) result.sha256=digest.substr(prefix.size());
            break;
        }
        cursor=end+1;
    }
    if(result.name.empty()||result.url.empty()||result.sha256.size()!=64)
        throw std::runtime_error("The latest PrusaSlicer release has no Windows ZIP with a verifiable SHA-256 digest.");
    if(result.url.rfind("https://github.com/prusa3d/PrusaSlicer/releases/download/",0)!=0)
        throw std::runtime_error("The PrusaSlicer download URL was not from its official GitHub release.");
    for(unsigned char c:result.tag)
        if(!(std::isalnum(c)||c=='_'||c=='-'||c=='.'))
            throw std::runtime_error("The PrusaSlicer release tag contains unsupported path characters.");
    return result;
}

class Sha256 {
public:
    Sha256() {
        NTSTATUS status=BCryptOpenAlgorithmProvider(&algorithm_,BCRYPT_SHA256_ALGORITHM,nullptr,0);
        if(!BCRYPT_SUCCESS(status)) throw std::runtime_error("Could not initialize SHA-256 verification (error "+std::to_string(static_cast<unsigned long>(status))+").");
        DWORD objectBytes=0,bytesWritten=0;
        status=BCryptGetProperty(algorithm_,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&objectBytes),sizeof(objectBytes),&bytesWritten,0);
        if(!BCRYPT_SUCCESS(status)) {
            BCryptCloseAlgorithmProvider(algorithm_,0);
            algorithm_=nullptr;
            throw std::runtime_error("Could not query SHA-256 workspace size.");
        }
        object_.resize(objectBytes);
        status=BCryptCreateHash(algorithm_,&hash_,object_.data(),objectBytes,nullptr,0,0);
        if(!BCRYPT_SUCCESS(status)) {
            BCryptCloseAlgorithmProvider(algorithm_,0);
            algorithm_=nullptr;
            throw std::runtime_error("Could not create the PrusaSlicer download hash.");
        }
    }
    ~Sha256() {
        if(hash_) BCryptDestroyHash(hash_);
        if(algorithm_) BCryptCloseAlgorithmProvider(algorithm_,0);
    }
    void update(const unsigned char* bytes,DWORD count) {
        const NTSTATUS status=BCryptHashData(hash_,const_cast<PUCHAR>(bytes),count,0);
        if(!BCRYPT_SUCCESS(status)) throw std::runtime_error("Could not hash the PrusaSlicer download.");
    }
    std::string finish() {
        std::array<unsigned char,32> digest{};
        const NTSTATUS status=BCryptFinishHash(hash_,digest.data(),static_cast<ULONG>(digest.size()),0);
        if(!BCRYPT_SUCCESS(status)) throw std::runtime_error("Could not finish SHA-256 verification.");
        static constexpr char hex[]="0123456789abcdef";
        std::string result;
        result.reserve(digest.size()*2);
        for(unsigned char byte:digest) {
            result.push_back(hex[byte>>4]);
            result.push_back(hex[byte&0x0f]);
        }
        return result;
    }
private:
    BCRYPT_ALG_HANDLE algorithm_{};
    BCRYPT_HASH_HANDLE hash_{};
    std::vector<unsigned char> object_;
};

std::wstring widenUtf8(const std::string& value) {
    if(value.empty()) return {};
    const int size=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0);
    if(size<=0) throw std::runtime_error("Could not convert a PrusaSlicer release path.");
    std::wstring result(static_cast<std::size_t>(size),L'\0');
    if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),result.data(),size)!=size)
        throw std::runtime_error("Could not convert a PrusaSlicer release path.");
    return result;
}

std::filesystem::path safeArchivePath(const std::string& archiveName) {
    if(archiveName.empty()||archiveName.size()>4096||archiveName.front()=='/'||archiveName.front()=='\\'||
       archiveName.find(':')!=std::string::npos||archiveName.find('\0')!=std::string::npos)
        throw std::runtime_error("The PrusaSlicer archive contains an unsafe path.");
    std::string normalized=archiveName;
    std::replace(normalized.begin(),normalized.end(),'\\','/');
    std::filesystem::path relative;
    std::size_t start=0;
    while(start<normalized.size()) {
        const auto end=normalized.find('/',start);
        const auto count=(end==std::string::npos?normalized.size():end)-start;
        const std::string component=normalized.substr(start,count);
        if(component.empty()) {
            if(end==std::string::npos) break;
            throw std::runtime_error("The PrusaSlicer archive contains an unsafe path.");
        }
        if(component=="."||component=="..") throw std::runtime_error("The PrusaSlicer archive contains a path traversal entry.");
        std::u8string utf8Component;
        utf8Component.reserve(component.size());
        for(unsigned char c:component) utf8Component.push_back(static_cast<char8_t>(c));
        relative/=std::filesystem::path(utf8Component);
        if(end==std::string::npos) break;
        start=end+1;
    }
    if(relative.empty()||relative.is_absolute()) throw std::runtime_error("The PrusaSlicer archive contains an unsafe path.");
    return relative;
}

struct ZipInput {
    std::ifstream file;
};

size_t zipRead(void* opaque,mz_uint64 fileOffset,void* buffer,size_t size) {
    auto* input=static_cast<ZipInput*>(opaque);
    if(fileOffset>static_cast<mz_uint64>((std::numeric_limits<std::streamoff>::max)())) return 0;
    input->file.clear();
    input->file.seekg(static_cast<std::streamoff>(fileOffset),std::ios::beg);
    if(!input->file) return 0;
    input->file.read(static_cast<char*>(buffer),static_cast<std::streamsize>(size));
    return static_cast<size_t>(input->file.gcount());
}

struct ZipOutput {
    std::ofstream file;
    std::uint64_t expectedSize{};
    std::uint64_t written{};
    const std::atomic_bool* cancel{};
};

size_t zipWrite(void* opaque,mz_uint64 fileOffset,const void* buffer,size_t size) {
    auto* output=static_cast<ZipOutput*>(opaque);
    if(output->cancel->load()||fileOffset!=output->written||size>output->expectedSize-output->written) return 0;
    output->file.write(static_cast<const char*>(buffer),static_cast<std::streamsize>(size));
    if(!output->file) return 0;
    output->written+=size;
    return size;
}

std::filesystem::path findEngineInTree(const std::filesystem::path& root) {
    std::filesystem::path gui,console;
    std::error_code error;
    for(std::filesystem::recursive_directory_iterator it(root,std::filesystem::directory_options::skip_permission_denied,error),end;
        it!=end;it.increment(error)) {
        if(error) { error.clear(); continue; }
        if(!it->is_regular_file(error)||error) { error.clear(); continue; }
        std::wstring name=it->path().filename().wstring();
        std::transform(name.begin(),name.end(),name.begin(),[](wchar_t c){return static_cast<wchar_t>(std::towlower(c));});
        if(name==L"prusa-slicer-console.exe") console=it->path();
        else if(name==L"prusa-slicer.exe") gui=it->path();
    }
    return console.empty()?gui:console;
}

void extractRelease(const std::filesystem::path& archive,const std::filesystem::path& staging,
                    const std::atomic_bool& cancel,PrusaSetupProgress& progress) {
    ZipInput input;
    input.file.open(archive,std::ios::binary);
    if(!input.file) throw std::runtime_error("Could not open the downloaded PrusaSlicer ZIP.");
    const auto archiveSize=std::filesystem::file_size(archive);
    mz_zip_archive zip{};
    zip.m_pRead=zipRead;
    zip.m_pIO_opaque=&input;
    if(!mz_zip_reader_init(&zip,archiveSize,0))
        throw std::runtime_error("The downloaded PrusaSlicer ZIP could not be opened.");
    struct ZipGuard {
        mz_zip_archive* zip;
        ~ZipGuard() { mz_zip_reader_end(zip); }
    } guard{&zip};

    const mz_uint count=mz_zip_reader_get_num_files(&zip);
    if(count==0||count>MaxArchiveEntries) throw std::runtime_error("The PrusaSlicer ZIP has an invalid number of entries.");
    std::uint64_t expandedTotal=0;
    for(mz_uint index=0;index<count;++index) {
        checkCancelled(cancel);
        mz_zip_archive_file_stat stat{};
        if(!mz_zip_reader_file_stat(&zip,index,&stat)) throw std::runtime_error("Could not read an entry in the PrusaSlicer ZIP.");
        if(stat.m_is_encrypted||!stat.m_is_supported) throw std::runtime_error("The PrusaSlicer ZIP contains an unsupported or encrypted entry.");
        const mz_uint nameLength=mz_zip_reader_get_filename(&zip,index,nullptr,0);
        if(nameLength==0||nameLength>4096) throw std::runtime_error("The PrusaSlicer ZIP contains an invalid entry name.");
        std::vector<char> nameBuffer(nameLength);
        if(mz_zip_reader_get_filename(&zip,index,nameBuffer.data(),nameLength)==0)
            throw std::runtime_error("Could not read an entry name in the PrusaSlicer ZIP.");
        const std::string name(nameBuffer.data(),nameLength-1);
        const auto relative=safeArchivePath(name);
        const auto destination=staging/relative;
        if(stat.m_is_directory) {
            std::filesystem::create_directories(destination);
            continue;
        }
        if(stat.m_uncomp_size>MaxExpandedBytes-expandedTotal)
            throw std::runtime_error("The PrusaSlicer ZIP expands beyond the 2 GiB safety limit.");
        expandedTotal+=stat.m_uncomp_size;
        std::filesystem::create_directories(destination.parent_path());
        if(std::filesystem::exists(destination))
            throw std::runtime_error("The PrusaSlicer ZIP contains duplicate file paths.");
        ZipOutput output;
        output.file.open(destination,std::ios::binary|std::ios::trunc);
        output.expectedSize=stat.m_uncomp_size;
        output.cancel=&cancel;
        if(!output.file||!mz_zip_reader_extract_to_callback(&zip,index,zipWrite,&output,0)) {
            if(cancel.load()) checkCancelled(cancel);
            throw std::runtime_error("Could not extract a file from the PrusaSlicer ZIP.");
        }
        output.file.flush();
        if(!output.file||output.written!=output.expectedSize)
            throw std::runtime_error("A file extracted from the PrusaSlicer ZIP was incomplete.");
        progress.bytesReceived.store(expandedTotal);
    }
}

std::string lowercase(std::string value) {
    std::transform(value.begin(),value.end(),value.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    return value;
}
}

std::filesystem::path downloadAndInstallPrusaSlicer(const std::filesystem::path& projectRoot,
                                                     const std::atomic_bool& cancel,
                                                     PrusaSetupProgress& progress) {
    progress.phase=PrusaSetupPhase::CheckingRelease;
    progress.bytesReceived=0;
    progress.bytesTotal=0;
    checkCancelled(cancel);

    std::string releaseJson;
    getHttps("api.github.com","/repos/prusa3d/PrusaSlicer/releases/latest",cancel,4*1024*1024,
        [](std::uint64_t){},
        [&](const unsigned char* bytes,DWORD count) {
            releaseJson.append(reinterpret_cast<const char*>(bytes),count);
        });
    const ReleaseAsset asset=findLatestWindowsZip(releaseJson);
    const std::string urlPrefix="https://github.com";
    const std::string assetPath=asset.url.substr(urlPrefix.size());
    const auto tools=projectRoot/L"tools";
    std::filesystem::create_directories(tools);
    const auto partial=tools/L"PrusaSlicer-download.zip.part";
    const auto archive=tools/widenUtf8(asset.name);
    const auto finalFolder=tools/L"PrusaSlicer"/widenUtf8(asset.tag);
    const auto staging=tools/(L".PrusaSlicer-"+widenUtf8(asset.tag)+L"-"+std::to_wstring(GetCurrentProcessId())+L".staging");
    if(std::filesystem::exists(finalFolder)||std::filesystem::exists(staging))
        throw std::runtime_error("A PrusaSlicer folder for this release already exists but was not detected. Remove that specific incomplete folder and retry setup.");

    progress.phase=PrusaSetupPhase::Downloading;
    progress.bytesReceived=0;
    progress.bytesTotal=0;
    Sha256 hash;
    try {
        std::ofstream output(partial,std::ios::binary|std::ios::trunc);
        if(!output) throw std::runtime_error("Could not create the PrusaSlicer download file in the project tools folder.");
        getHttps("github.com",assetPath,cancel,MaxDownloadBytes,
            [&](std::uint64_t total) { progress.bytesTotal=total; },
            [&](const unsigned char* bytes,DWORD count) {
                output.write(reinterpret_cast<const char*>(bytes),count);
                if(!output) throw std::runtime_error("Could not write the PrusaSlicer download to the project folder.");
                hash.update(bytes,count);
                progress.bytesReceived+=count;
            });
        output.flush();
        if(!output) throw std::runtime_error("Could not finish writing the PrusaSlicer download.");
        output.close();
        if(lowercase(hash.finish())!=lowercase(asset.sha256))
            throw std::runtime_error("The PrusaSlicer download failed GitHub's published SHA-256 verification.");
        if(!MoveFileExW(partial.c_str(),archive.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Could not finalize the verified PrusaSlicer download (Windows error "+std::to_string(GetLastError())+").");
    } catch(const std::exception& e) {
        std::error_code cleanupError;
        std::filesystem::remove(partial,cleanupError);
        if(cleanupError)
            throw std::runtime_error(std::string(e.what())+" The incomplete download could not be removed: "+cleanupError.message());
        throw;
    }

    progress.phase=PrusaSetupPhase::Extracting;
    progress.bytesReceived=0;
    progress.bytesTotal=0;
    std::filesystem::create_directories(staging);
    try {
        extractRelease(archive,staging,cancel,progress);
        const auto stagedEngine=findEngineInTree(staging);
        if(stagedEngine.empty()) throw std::runtime_error("The official ZIP did not contain prusa-slicer-console.exe or prusa-slicer.exe.");
        const auto relativeEngine=stagedEngine.lexically_relative(staging);
        const auto destinationRoot=tools/L"PrusaSlicer"/widenUtf8(asset.tag);
        std::filesystem::create_directories(destinationRoot.parent_path());
        std::filesystem::rename(staging,destinationRoot);
        return destinationRoot/relativeEngine;
    } catch(const std::exception& e) {
        std::error_code cleanupError;
        std::filesystem::remove_all(staging,cleanupError);
        if(cleanupError)
            throw std::runtime_error(std::string(e.what())+" Partial extraction remains at "+staging.string()+": "+cleanupError.message());
        throw;
    }
}
}
