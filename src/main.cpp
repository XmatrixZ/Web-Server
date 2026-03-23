#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <cstring>
#include <sstream>
#include <string>
#include <unordered_map>


#include <thread>
#include <vector>
#include <queue>
#include <mutex>
#include <condition_variable>

#include <fstream>



struct HttpRequest{
    std::string method;
    std::string path;
    std::string version;

    std::unordered_map<std::string, std::string> headers;
};

HttpRequest parseRequest(const std:: string& rawRequest){
    
    HttpRequest req;

    std::stringstream requestStream(rawRequest);

    std::string requestLine;


    std::getline(requestStream, requestLine);

    std::stringstream linestream(requestLine);
    
    linestream >> req.method >> req.path >> req.version;

    while(std::getline(requestStream, requestLine)){
        
        // Stop when we hit empty line (\r\n)
        if(requestLine == "\r" || requestLine.empty()){
            break;
        }
        
        if(requestLine.back() == '\r'){
            requestLine.pop_back();
        }

        size_t colonPos = requestLine.find(':');

        if(colonPos != std::string::npos){
            
            std::string key = requestLine.substr(0,colonPos);
            std::string value = requestLine.substr(colonPos+1);

            if(!value.empty() && value[0] == ' '){
                value.erase(0,1);
            }
            
            req.headers[key] = value;
        }
    }

    return req;

}

std::queue<int> taskQueue;            // stores client sockets
std::mutex queueMutex;                // protects queue
std::condition_variable condition;    // wakes threads
bool stop = false;                    // shutdowns control


std::string readFile(const std::string& path) {
    std::ifstream file(path);

    if (!file.is_open()) {
        return "";
    }

    std::stringstream buffer;
    buffer << file.rdbuf();

    return buffer.str();
}

std::string getContentType(const std::string& path) {
    if (path.find(".html") != std::string::npos)
        return "text/html";
    if (path.find(".css") != std::string::npos)
        return "text/css";
    if (path.find(".js") != std::string::npos)
        return "application/javascript";

    return "text/plain";
}



void worker(){
    
    while(true){
        int client_socket;
        {
            std::unique_lock<std::mutex> lock(queueMutex);

            condition.wait(lock, [] {
                return !taskQueue.empty() || stop;
            });

            if(stop && taskQueue.empty()){
                return;
            }

            client_socket = taskQueue.front();
            taskQueue.pop();
        }

        char buffer[3000] = {0}; // Memory used to store incoming data

        read(client_socket, buffer, 3000);

        std::string rawRequest(buffer);

        HttpRequest request = parseRequest(rawRequest);

        std::cout << "\n--- New Request ---\n";
        std::cout << "\nParsed Request:" << std::endl;
        std::cout << "Method: " << request.method << std::endl;
        std::cout << "Path: " << request.path << std::endl;
        std::cout << "Version: " << request.version << std::endl;

        std::cout<< "\nHeaders:" << std::endl;
        for(const auto& pair: request.headers){
            std::cout << pair.first << " : " << pair.second << std::endl;
        }

        std::string filePath = "./www" + request.path;

        if(request.path == "/"){
            filePath = "./www/index.html";
        }

        std::string fileContent = readFile(filePath);

        std::string response;

        if (!fileContent.empty()) {

            std::string contentType = getContentType(filePath);

            response =
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: " + contentType + "\r\n"
                "\r\n" +
                fileContent;

        } else {

            response =
                "HTTP/1.1 404 Not Found\r\n"
                "Content-Type: text/plain\r\n"
                "\r\n"
                "404 - File Not Found";
        }
        
        write(client_socket, response.c_str(), response.size());

        close(client_socket);
        std::cout << std::endl << std::endl << std::endl;
    }
}


int main(){
    int server_fd;
    int client_socket;
    int port = 8080;

    struct sockaddr_in address;
    int addrlen = sizeof(address);
    
    server_fd = socket(AF_INET, SOCK_STREAM, 0);

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(port);

    bind(server_fd, (struct sockaddr *)&address, sizeof(address));

    listen(server_fd, 5);
    std::cout << "Server listening to port " << port << std::endl;

    int threadCount = 4;
    std::vector<std::thread> threads;

    for(int i = 0; i < threadCount; i++){
        threads.emplace_back(worker);
    }

    while(true){

        // Accept here waits for someone to hit the server
        client_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen);

        if(client_socket < 0){
            std::cerr << "Accept failed\n";
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(queueMutex);
            taskQueue.push(client_socket);
        }

        condition.notify_one();
    }
    
    close(server_fd);

    return 0;
}