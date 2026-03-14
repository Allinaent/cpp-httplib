#include <httplib.h>
#include <iostream>
#include <fstream>
#include <string>
#include <thread>
#include <chrono>

bool on_client_upload_progress(size_t current, size_t total) {
    std::cout << "Client upload: " << current << "/" << total << " bytes" << std::endl;
    return true;
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cout << "Usage: " << argv[0] << " <file_path>" << std::endl;
        return 1;
    }

    std::string file_path = argv[1];
    std::ifstream file(file_path, std::ios::binary | std::ios::ate);
    if (!file) {
        std::cerr << "Cannot open file: " << file_path << std::endl;
        return 1;
    }

    size_t file_size = file.tellg();
    file.seekg(0, std::ios::beg);
    std::string content(static_cast<size_t>(file_size), '\0');
    if (!file.read(&content[0], file_size)) {
        std::cerr << "Failed to read file" << std::endl;
        return 1;
    }
    file.close();

    size_t last_slash = file_path.find_last_of("/\\");
    std::string filename = (last_slash != std::string::npos) 
                          ? file_path.substr(last_slash + 1) 
                          : file_path;

    httplib::Client cli("localhost", 8080);
    cli.set_connection_timeout(30);
    cli.set_read_timeout(30);
    cli.set_write_timeout(30);

    httplib::UploadFormDataItems items = {
        {"file", content, filename, "application/octet-stream"}
    };

    std::cout << "Uploading " << filename << " (" << file_size << " bytes)..." << std::endl;

    auto res = cli.Post("/upload", items, on_client_upload_progress);

    if (res) {
        std::cout << "Response status: " << res->status << std::endl;
        std::cout << "Response body: " << res->body << std::endl;
    } else {
        std::cerr << "Request failed: " << httplib::to_string(res.error()) << std::endl;
        return 1;
    }

    return 0;
}
