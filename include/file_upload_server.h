#ifndef FILE_UPLOAD_SERVER_H
#define FILE_UPLOAD_SERVER_H

#include <httplib.h>
#include <string>

class UploadServer {
 private:
     httplib::Server svr;
     std::string upload_dir;
     size_t max_file_size;
     
     bool save_file(const std::string& filename, const std::string& content);
     std::string get_file_size_str(size_t bytes);
     
 public:
     UploadServer(const std::string& dir, size_t max_size);
     void start(int port);
     void stop();
 };

#endif