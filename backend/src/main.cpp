#include <iostream>
#include <csignal>
#include <cstdlib>
#include "server.h"
#include "logger.h"

using namespace hcs;

// 全局服务器指针，用于信号处理
static Server* g_server = nullptr;

void signalHandler(int signum) {
    std::cout << "\nReceived signal " << signum << ", shutting down..." << std::endl;
    
    if (g_server) {
        g_server->stop();
    }
}

void setupSignalHandlers() {
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    signal(SIGPIPE, SIG_IGN);  // 忽略 SIGPIPE
}

void printBanner() {
    std::cout << R"(
    ╦ ╦╔═╗╔═╗  ╔═╗┌─┐┬─┐┬  ┬┌─┐┬─┐
    ╠═╣║  ╚═╗  ╚═╗├┤ ├┬┘└┐┌┘├┤ ├┬┘
    ╩ ╩╚═╝╚═╝  ╚═╝└─┘┴└─ └┘ └─┘┴└─
    High Concurrency Server v1.0
    )" << std::endl;
}

int main(int argc, char* argv[]) {
    printBanner();
    
    // 解析命令行参数
    ServerConfig config;
    
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        
        if (arg == "-p" || arg == "--port") {
            if (i + 1 < argc) {
                config.port = static_cast<uint16_t>(std::atoi(argv[++i]));
            }
        } else if (arg == "-h" || arg == "--host") {
            if (i + 1 < argc) {
                config.host = argv[++i];
            }
        } else if (arg == "-t" || arg == "--threads") {
            if (i + 1 < argc) {
                config.threadPoolSize = std::atoi(argv[++i]);
            }
        } else if (arg == "--help") {
            std::cout << "Usage: " << argv[0] << " [options]\n"
                      << "Options:\n"
                      << "  -p, --port <port>      Server port (default: 8080)\n"
                      << "  -h, --host <host>      Server host (default: 0.0.0.0)\n"
                      << "  -t, --threads <num>    Thread pool size (default: auto)\n"
                      << "  --help                 Show this help message\n";
            return 0;
        }
    }
    
    // 设置日志级别
    Logger::getInstance().setLevel(LogLevel::INFO);
    
    // 设置信号处理
    setupSignalHandlers();
    
    // 创建服务器
    Server server(config);
    g_server = &server;
    
    // 初始化
    if (!server.init()) {
        LOG_FATAL("Failed to initialize server");
        return 1;
    }
    
    // 启动服务器
    server.start();
    
    return 0;
}
