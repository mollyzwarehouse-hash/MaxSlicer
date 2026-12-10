#include "qidi_printer.hpp"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <fstream>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>

namespace ms {
namespace {
constexpr unsigned short QidiPort=3000;
constexpr int UploadChunkSize=1280;
constexpr int ReceiveTimeoutMs=2500;
constexpr int DiscoveryReceiveTimeoutMs=200;
constexpr int DiscoveryWindowMs=2000;
constexpr std::uintptr_t InvalidSocket=static_cast<std::uintptr_t>(~std::uintptr_t{0});

class WinsockSession {
public:
    WinsockSession() {
        WSADATA data{};
        const int result=WSAStartup(MAKEWORD(2,2),&data);
        if(result!=0) throw std::runtime_error("Could not initialize Windows networking (Winsock error "+std::to_string(result)+").");
    }
    ~WinsockSession() { WSACleanup(); }
    WinsockSession(const WinsockSession&)=delete;
    WinsockSession& operator=(const WinsockSession&)=delete;
};

class SocketGuard {
public:
    explicit SocketGuard(SOCKET socket):socket_(socket) {}
    ~SocketGuard() { if(socket_!=INVALID_SOCKET) closesocket(socket_); }
    SocketGuard(const SocketGuard&)=delete;
    SocketGuard& operator=(const SocketGuard&)=delete;
private:
    SOCKET socket_;
};

std::string trim(std::string value) {
    const auto first=value.find_first_not_of(" \t\r\n");
    if(first==std::string::npos) return {};
    const auto last=value.find_last_not_of(" \t\r\n");
    return value.substr(first,last-first+1);
}
std::string lowercase(std::string value) {
    std::transform(value.begin(),value.end(),value.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    return value;
}
bool isAcknowledgement(const std::string& value) {
    const std::string normalized=lowercase(trim(value));
    return normalized.rfind("ok",0)==0||normalized.find("done saving file")!=std::string::npos;
}
std::optional<std::uint32_t> resendOffset(const std::string& response) {
    const std::string normalized=lowercase(response);
    const auto marker=normalized.find("resend");
    if(marker==std::string::npos) return std::nullopt;
    std::size_t digits=marker+6;
    while(digits<normalized.size()&&std::isspace(static_cast<unsigned char>(normalized[digits]))) ++digits;
    if(digits==normalized.size()||!std::isdigit(static_cast<unsigned char>(normalized[digits])))
        throw std::runtime_error("The printer requested a resend without a valid byte offset: "+trim(response));
    std::size_t end=digits;
    while(end<normalized.size()&&std::isdigit(static_cast<unsigned char>(normalized[end]))) ++end;
    const auto parsed=std::stoull(normalized.substr(digits,end-digits));
    if(parsed>std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("The printer requested a resend beyond the protocol's 4 GiB offset limit.");
    return static_cast<std::uint32_t>(parsed);
}
}

std::vector<QidiDiscoveredPrinter> QidiPrinterClient::discoverPrinters(const std::atomic_bool* cancel) {
    WinsockSession winsock;
    const SOCKET socketHandle=::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(socketHandle==INVALID_SOCKET)
        throw std::runtime_error("Could not create the QIDI discovery socket (Winsock error "+std::to_string(WSAGetLastError())+").");
    SocketGuard socketGuard(socketHandle);

    const int broadcastEnabled=1;
    if(setsockopt(socketHandle,SOL_SOCKET,SO_BROADCAST,reinterpret_cast<const char*>(&broadcastEnabled),sizeof(broadcastEnabled))==SOCKET_ERROR)
        throw std::runtime_error("Could not enable UDP broadcast (Winsock error "+std::to_string(WSAGetLastError())+").");

    sockaddr_in local{};
    local.sin_family=AF_INET;
    local.sin_addr.s_addr=htonl(INADDR_ANY);
    local.sin_port=0;
    if(bind(socketHandle,reinterpret_cast<const sockaddr*>(&local),sizeof(local))==SOCKET_ERROR)
        throw std::runtime_error("Could not bind the QIDI discovery socket (Winsock error "+std::to_string(WSAGetLastError())+").");

    DWORD timeout=DiscoveryReceiveTimeoutMs;
    if(setsockopt(socketHandle,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<const char*>(&timeout),sizeof(timeout))==SOCKET_ERROR)
        throw std::runtime_error("Could not set the QIDI discovery timeout (Winsock error "+std::to_string(WSAGetLastError())+").");

    sockaddr_in target{};
    target.sin_family=AF_INET;
    target.sin_port=htons(QidiPort);
    target.sin_addr.s_addr=htonl(INADDR_BROADCAST);
    constexpr char command[]="M99999";
    const int sent=sendto(socketHandle,command,static_cast<int>(sizeof(command)-1),0,
                          reinterpret_cast<const sockaddr*>(&target),sizeof(target));
    if(sent==SOCKET_ERROR||sent!=static_cast<int>(sizeof(command)-1))
        throw std::runtime_error("Could not broadcast the QIDI discovery command (Winsock error "+std::to_string(WSAGetLastError())+").");

    std::vector<QidiDiscoveredPrinter> printers;
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(DiscoveryWindowMs);
    while(std::chrono::steady_clock::now()<deadline) {
        if(cancel&&cancel->load()) throw std::runtime_error("Printer discovery cancelled.");
        std::array<char,4096> buffer{};
        sockaddr_in source{};
        int sourceLength=sizeof(source);
        const int received=recvfrom(socketHandle,buffer.data(),static_cast<int>(buffer.size()),0,
                                    reinterpret_cast<sockaddr*>(&source),&sourceLength);
        if(received==SOCKET_ERROR) {
            const int error=WSAGetLastError();
            if(error==WSAETIMEDOUT||error==WSAEWOULDBLOCK) continue;
            throw std::runtime_error("Could not receive a QIDI discovery response (Winsock error "+std::to_string(error)+").");
        }
        if(source.sin_family!=AF_INET||ntohs(source.sin_port)!=QidiPort) continue;

        std::array<char,INET_ADDRSTRLEN> address{};
        if(!inet_ntop(AF_INET,&source.sin_addr,address.data(),static_cast<DWORD>(address.size()))) continue;
        const std::string ipv4(address.data());
        if(std::any_of(printers.begin(),printers.end(),[&](const QidiDiscoveredPrinter& printer){return printer.ipv4Address==ipv4;}))
            continue;

        std::string response(buffer.data(),static_cast<std::size_t>(received));
        response.erase(std::remove_if(response.begin(),response.end(),[](unsigned char c) {
            return c<0x20&&c!='\r'&&c!='\n'&&c!='\t';
        }),response.end());
        if(response.size()>512) response.resize(512);
        printers.push_back({ipv4,trim(std::move(response))});
    }
    std::sort(printers.begin(),printers.end(),[](const QidiDiscoveredPrinter& a,const QidiDiscoveredPrinter& b) {
        return a.ipv4Address<b.ipv4Address;
    });
    return printers;
}

QidiPrinterClient::QidiPrinterClient(const std::string& ipv4Address,const std::atomic_bool* cancel):cancel_(cancel) {
    IN_ADDR parsed{};
    if(inet_pton(AF_INET,ipv4Address.c_str(),&parsed)!=1||parsed.s_addr==htonl(INADDR_ANY)||parsed.s_addr==INADDR_BROADCAST)
        throw std::runtime_error("Enter the printer's explicit unicast IPv4 address.");
    printerAddress_=parsed.s_addr;

    WSADATA data{};
    const int startupResult=WSAStartup(MAKEWORD(2,2),&data);
    if(startupResult!=0) throw std::runtime_error("Could not initialize Windows networking (Winsock error "+std::to_string(startupResult)+").");
    winsockStarted_=true;

    SOCKET socketHandle=::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(socketHandle==INVALID_SOCKET) {
        const int error=WSAGetLastError();
        WSACleanup();
        winsockStarted_=false;
        throw std::runtime_error("Could not create the QIDI UDP socket (Winsock error "+std::to_string(error)+").");
    }
    socket_=static_cast<std::uintptr_t>(socketHandle);

    sockaddr_in local{};
    local.sin_family=AF_INET;
    local.sin_addr.s_addr=htonl(INADDR_ANY);
    local.sin_port=0;
    if(bind(socketHandle,reinterpret_cast<const sockaddr*>(&local),sizeof(local))==SOCKET_ERROR) {
        const int error=WSAGetLastError();
        closesocket(socketHandle);
        socket_=InvalidSocket;
        WSACleanup();
        winsockStarted_=false;
        throw std::runtime_error("Could not bind the QIDI UDP socket (Winsock error "+std::to_string(error)+").");
    }
    DWORD timeout=ReceiveTimeoutMs;
    if(setsockopt(socketHandle,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<const char*>(&timeout),sizeof(timeout))==SOCKET_ERROR) {
        const int error=WSAGetLastError();
        closesocket(socketHandle);
        socket_=InvalidSocket;
        WSACleanup();
        winsockStarted_=false;
        throw std::runtime_error("Could not set the QIDI socket timeout (Winsock error "+std::to_string(error)+").");
    }
}

QidiPrinterClient::~QidiPrinterClient() {
    if(socket_!=InvalidSocket) closesocket(static_cast<SOCKET>(socket_));
    if(winsockStarted_) WSACleanup();
}

void QidiPrinterClient::sendPacket(const char* data,int size) {
    sockaddr_in target{};
    target.sin_family=AF_INET;
    target.sin_port=htons(QidiPort);
    target.sin_addr.s_addr=printerAddress_;
    const int sent=sendto(static_cast<SOCKET>(socket_),data,size,0,reinterpret_cast<const sockaddr*>(&target),sizeof(target));
    if(sent==SOCKET_ERROR||sent!=size) {
        const int error=WSAGetLastError();
        throw std::runtime_error("Could not send data to the configured printer address (Winsock error "+std::to_string(error)+").");
    }
}

std::string QidiPrinterClient::receiveText() {
    std::array<char,4096> buffer{};
    sockaddr_in source{};
    int sourceLength=sizeof(source);
    const int received=recvfrom(static_cast<SOCKET>(socket_),buffer.data(),static_cast<int>(buffer.size()),0,
                                reinterpret_cast<sockaddr*>(&source),&sourceLength);
    if(received==SOCKET_ERROR) {
        const int error=WSAGetLastError();
        if(error==WSAETIMEDOUT||error==WSAEWOULDBLOCK) return {};
        throw std::runtime_error("Could not receive a response from the configured printer address (Winsock error "+std::to_string(error)+").");
    }
    if(source.sin_addr.s_addr!=printerAddress_||ntohs(source.sin_port)!=QidiPort) return {};
    return std::string(buffer.data(),static_cast<std::size_t>(received));
}

std::string QidiPrinterClient::sendCommand(const std::string& command) {
    ensureNotCancelled();
    sendPacket(command.data(),static_cast<int>(command.size()));
    const auto response=receiveText();
    if(response.empty()) throw std::runtime_error("The printer did not answer command "+command+" within the timeout.");
    if(lowercase(response).find("error")!=std::string::npos)
        throw std::runtime_error("The printer rejected command "+command+": "+trim(response));
    return response;
}

void QidiPrinterClient::ensureNotCancelled() const {
    if(cancel_&&cancel_->load()) throw std::runtime_error("Printer operation cancelled.");
}

void QidiPrinterClient::verifyPrinter() {
    const auto response=sendCommand("M4001");
    if(lowercase(response).find("ok")==std::string::npos||response.find("X:")==std::string::npos)
        throw std::runtime_error("The configured address did not identify a compatible QIDI X-MAX response.");
}

std::string QidiPrinterClient::readStatus() {
    return sendCommand("M4000");
}

std::vector<QidiStorageFile> QidiPrinterClient::listFiles() {
    sendPacket("M20",3);
    std::vector<QidiStorageFile> files;
    bool started=false;
    auto consumeLine=[&](std::string line) {
        line=trim(std::move(line));
        if(line.empty()) return false;
        const auto lowerLine=lowercase(line);
        if(lowerLine.find("begin file list")!=std::string::npos) {
            started=true;
            return false;
        }
        if(lowerLine.find("end file list")!=std::string::npos) {
            if(!started) throw std::runtime_error("The printer returned an incomplete SD-card listing.");
            return true;
        }
        if(!started) return false;
        const auto colon=line.find(':');
        if(colon!=std::string::npos&&lowercase(line.substr(0,colon)).find("message")!=std::string::npos)
            line=trim(line.substr(colon+1));
        if(line.empty()||lowercase(line)=="ok"||files.size()>=500) return false;

        const auto separator=line.find_last_of(" \t");
        if(separator==std::string::npos) {
            files.push_back({line,0});
            return false;
        }
        const std::string sizeText=trim(line.substr(separator+1));
        std::uint64_t size=0;
        try {
            std::size_t parsedLength=0;
            size=std::stoull(sizeText,&parsedLength);
            if(parsedLength!=sizeText.size()) throw std::invalid_argument("trailing data");
        } catch(const std::invalid_argument&) {
            files.push_back({line,0});
            return false;
        } catch(const std::out_of_range&) {
            files.push_back({line,0});
            return false;
        }
        const std::string name=trim(line.substr(0,separator));
        if(!name.empty()) files.push_back({name,size});
        return false;
    };
    for(std::size_t messages=0;messages<512;messages++) {
        ensureNotCancelled();
        std::string response=receiveText();
        if(response.empty()) throw std::runtime_error("Timed out while reading the printer's SD-card file list.");
        std::istringstream lines(response);
        std::string line;
        while(std::getline(lines,line)) if(consumeLine(std::move(line))) return files;
    }
    throw std::runtime_error("The printer did not terminate its SD-card file listing.");
}

std::string QidiPrinterClient::validateFilename(const std::string& filename,const char* extension) {
    if(filename.empty()||filename.size()>180||filename=="."||filename=="..")
        throw std::runtime_error("The printer filename is empty or too long.");
    const auto dot=filename.find_last_of('.');
    if(dot==std::string::npos||lowercase(filename.substr(dot))!=extension)
        throw std::runtime_error(std::string("Only ")+extension+" files are allowed for this printer operation.");
    for(unsigned char c:filename) {
        if(!(std::isalnum(c)||c=='_'||c=='-'||c=='.'||c==' '))
            throw std::runtime_error("The printer filename contains unsupported characters.");
    }
    return filename;
}

void QidiPrinterClient::uploadChunk(const unsigned char* data,int size) {
    sendPacket(reinterpret_cast<const char*>(data),size);
}

std::string QidiPrinterClient::uploadGCode(const std::filesystem::path& path) {
    const std::string filename=validateFilename(path.filename().string(),".gcode");
    const std::uintmax_t fileSize=std::filesystem::file_size(path);
    if(fileSize==0||fileSize>std::numeric_limits<std::uint32_t>::max())
        throw std::runtime_error("The G-code file is empty or exceeds the printer protocol's 4 GiB limit.");
    std::ifstream input(path,std::ios::binary);
    if(!input) throw std::runtime_error("Could not open the G-code file for printer upload: "+path.string());

    std::array<unsigned char,UploadChunkSize> chunk{};
    std::array<unsigned char,UploadChunkSize+6> lastPacket{};
    std::uint32_t offset=0;
    int lastPacketSize=0;
    std::size_t resendCount=0;
    bool fileOpen=true;
    try {
        const auto startResponse=sendCommand("M28 "+filename);
        if(!isAcknowledgement(startResponse)) throw std::runtime_error("The printer did not accept the G-code upload request.");

        for(;;) {
            while(offset<fileSize) {
                ensureNotCancelled();
                input.clear();
                input.seekg(static_cast<std::streamoff>(offset),std::ios::beg);
                if(!input) throw std::runtime_error("Could not seek to the requested G-code byte offset during upload.");
                const auto wanted=static_cast<std::streamsize>(std::min<std::uintmax_t>(chunk.size(),fileSize-offset));
                input.read(reinterpret_cast<char*>(chunk.data()),wanted);
                const auto count=static_cast<int>(input.gcount());
                if(count!=wanted) throw std::runtime_error("Could not read the complete G-code file during upload.");

                std::array<unsigned char,UploadChunkSize+6> packet{};
                std::copy_n(chunk.data(),count,packet.data());
                packet[static_cast<std::size_t>(count)+0]=static_cast<unsigned char>(offset&0xff);
                packet[static_cast<std::size_t>(count)+1]=static_cast<unsigned char>((offset>>8)&0xff);
                packet[static_cast<std::size_t>(count)+2]=static_cast<unsigned char>((offset>>16)&0xff);
                packet[static_cast<std::size_t>(count)+3]=static_cast<unsigned char>((offset>>24)&0xff);
                unsigned char checksum=0;
                for(int i=0;i<count+4;i++) checksum^=packet[static_cast<std::size_t>(i)];
                packet[static_cast<std::size_t>(count)+4]=checksum;
                packet[static_cast<std::size_t>(count)+5]=0x83;

                bool acknowledged=false;
                bool resendRequested=false;
                for(int attempt=0;attempt<3&&!acknowledged&&!resendRequested;attempt++) {
                    ensureNotCancelled();
                    uploadChunk(packet.data(),count+6);
                    const auto response=receiveText();
                    if(const auto requested=resendOffset(response)) {
                        if(++resendCount>100)
                            throw std::runtime_error("The printer exceeded the maximum number of G-code resend requests.");
                        if(*requested>fileSize)
                            throw std::runtime_error("The printer requested a G-code resend beyond the file length.");
                        offset=*requested;
                        resendRequested=true;
                    }
                    else if(isAcknowledgement(response)) acknowledged=true;
                }
                if(resendRequested) continue;
                if(!acknowledged)
                    throw std::runtime_error("The printer stopped acknowledging the G-code upload at byte "+std::to_string(offset)+".");
                lastPacket=packet;
                lastPacketSize=count+6;
                offset+=static_cast<std::uint32_t>(count);
            }

            if(lastPacketSize==0) throw std::runtime_error("The G-code upload produced no data packets.");
            int finalAcknowledgements=0;
            bool restartAtRequestedOffset=false;
            for(int attempt=0;attempt<12&&finalAcknowledgements<5;attempt++) {
                ensureNotCancelled();
                uploadChunk(lastPacket.data(),lastPacketSize);
                const auto response=receiveText();
                if(const auto requested=resendOffset(response)) {
                    if(++resendCount>100)
                        throw std::runtime_error("The printer exceeded the maximum number of G-code resend requests.");
                    if(*requested>fileSize)
                        throw std::runtime_error("The printer requested a G-code resend beyond the file length.");
                    offset=*requested;
                    restartAtRequestedOffset=true;
                    break;
                }
                else if(isAcknowledgement(response)) ++finalAcknowledgements;
            }
            if(restartAtRequestedOffset) continue;
            if(finalAcknowledgements<5)
                throw std::runtime_error("The printer did not confirm the end of the G-code data stream.");
            break;
        }
        const auto finishResponse=sendCommand("M29");
        if(!isAcknowledgement(finishResponse)) throw std::runtime_error("The printer did not confirm saving the uploaded G-code.");
        fileOpen=false;
    } catch(const std::exception& transferError) {
        if(fileOpen) {
            try {
                sendPacket("M29",3);
                const auto response=receiveText();
                if(!isAcknowledgement(response)) throw std::runtime_error("The printer did not acknowledge upload cleanup.");
            } catch(const std::exception& cleanupError) {
                throw std::runtime_error(std::string(transferError.what())+" The upload could not be cleanly closed: "+cleanupError.what());
            }
        }
        throw;
    }
    return filename;
}

void QidiPrinterClient::startPrint(const std::string& filename) {
    const auto safeName=validateFilename(filename,".gcode");
    sendCommand("M4001\r\nM6030 \":"
        +safeName+"\" I1");
}

void QidiPrinterClient::deleteStorageFile(const std::string& filename) {
    const auto extension=lowercase(std::filesystem::path(filename).extension().string());
    if(extension!=".stl"&&extension!=".gcode")
        throw std::runtime_error("Only STL and G-code files can be deleted from printer storage.");
    const auto safeName=validateFilename(filename,extension.c_str());
    const auto response=sendCommand("M30 "+safeName);
    if(!isAcknowledgement(response)) throw std::runtime_error("The printer did not confirm deleting the selected file.");
}
}
