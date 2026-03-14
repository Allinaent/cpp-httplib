#include "../include/file_upload_server.h"
#include <iostream>
#include <cstdlib>

int main(int argc, char* argv[]) {
    std::string upload_dir = "./uploads";
    size_t max_file_size = 100 * 1024 * 1024; // 100MB default
    int port = 8080;

    if (argc > 1) {
        upload_dir = argv[1];
    }
    if (argc > 2) {
        max_file_size = std::stoul(argv[2]);
    }
    if (argc > 3) {
        port = std::stoi(argv[3]);
    }

    UploadServer server(upload_dir, max_file_size);
    server.start(port);

    return 0;
}
