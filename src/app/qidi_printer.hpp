#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace ms {
struct QidiStorageFile {
    std::string name;
    std::uint64_t sizeBytes{};
};

struct QidiDiscoveredPrinter {
    std::string ipv4Address;
    std::string response;
};

class QidiPrinterClient {
public:
    explicit QidiPrinterClient(const std::string& ipv4Address,const std::atomic_bool* cancel=nullptr);
    ~QidiPrinterClient();
    QidiPrinterClient(const QidiPrinterClient&)=delete;
    QidiPrinterClient& operator=(const QidiPrinterClient&)=delete;

    static std::vector<QidiDiscoveredPrinter> discoverPrinters(const std::atomic_bool* cancel=nullptr);
    void verifyPrinter();
    std::string readStatus();
    std::vector<QidiStorageFile> listFiles();
    std::string uploadGCode(const std::filesystem::path& path);
    void startPrint(const std::string& filename);
    void deleteStorageFile(const std::string& filename);

private:
    std::string receiveText();
    std::string sendCommand(const std::string& command);
    void sendPacket(const char* data,int size);
    void uploadChunk(const unsigned char* data,int size);
    void ensureNotCancelled() const;
    static std::string validateFilename(const std::string& filename,const char* extension);

    std::uintptr_t socket_{static_cast<std::uintptr_t>(~std::uintptr_t{0})};
    bool winsockStarted_{};
    std::uint32_t printerAddress_{};
    const std::atomic_bool* cancel_{};
};
}
