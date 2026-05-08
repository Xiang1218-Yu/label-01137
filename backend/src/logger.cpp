#include "logger.h"

namespace hcs {

Logger& Logger::getInstance() {
    static Logger instance;
    return instance;
}

Logger::Logger() 
    : level_(LogLevel::INFO)
    , consoleOutput_(true) {
}

Logger::~Logger() {
    if (fileStream_.is_open()) {
        fileStream_.close();
    }
}

void Logger::setLevel(LogLevel level) {
    std::lock_guard<std::mutex> lock(mutex_);
    level_ = level;
}

LogLevel Logger::getLevel() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return level_;
}

void Logger::setConsoleOutput(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    consoleOutput_ = enabled;
}

bool Logger::setLogFile(const std::string& filename) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (fileStream_.is_open()) {
        fileStream_.close();
    }
    
    fileStream_.open(filename, std::ios::app);
    return fileStream_.is_open();
}

std::string Logger::levelToString(LogLevel level) const {
    switch (level) {
        case LogLevel::DEBUG: return "DEBUG";
        case LogLevel::INFO:  return "INFO ";
        case LogLevel::WARN:  return "WARN ";
        case LogLevel::ERROR: return "ERROR";
        case LogLevel::FATAL: return "FATAL";
        default: return "UNKNOWN";
    }
}

std::string Logger::getTimestamp() const {
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;
    
    std::stringstream ss;
    ss << std::put_time(std::localtime(&time), "%Y-%m-%d %H:%M:%S");
    ss << '.' << std::setfill('0') << std::setw(3) << ms.count();
    return ss.str();
}

std::string Logger::formatMessage(LogLevel level, const std::string& message,
                                   const char* file, int line) const {
    std::stringstream ss;
    ss << "[" << getTimestamp() << "] ";
    ss << "[" << levelToString(level) << "] ";
    
    if (file != nullptr && line > 0) {
        // 只保留文件名，不包含路径
        std::string filename(file);
        size_t pos = filename.find_last_of("/\\");
        if (pos != std::string::npos) {
            filename = filename.substr(pos + 1);
        }
        ss << "[" << filename << ":" << line << "] ";
    }
    
    ss << message;
    return ss.str();
}

void Logger::log(LogLevel level, const std::string& message,
                 const char* file, int line) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    // 检查日志级别
    if (level < level_) {
        return;
    }
    
    std::string formattedMsg = formatMessage(level, message, file, line);
    
    // 控制台输出（带颜色）
    if (consoleOutput_) {
        const char* color = "\033[0m"; // 默认
        switch (level) {
            case LogLevel::DEBUG: color = "\033[36m"; break; // 青色
            case LogLevel::INFO:  color = "\033[32m"; break; // 绿色
            case LogLevel::WARN:  color = "\033[33m"; break; // 黄色
            case LogLevel::ERROR: color = "\033[31m"; break; // 红色
            case LogLevel::FATAL: color = "\033[35m"; break; // 紫色
            default: break;
        }
        std::cout << color << formattedMsg << "\033[0m" << std::endl;
    }
    
    // 文件输出
    if (fileStream_.is_open()) {
        fileStream_ << formattedMsg << std::endl;
        fileStream_.flush();
    }
}

void Logger::debug(const std::string& message, const char* file, int line) {
    log(LogLevel::DEBUG, message, file, line);
}

void Logger::info(const std::string& message, const char* file, int line) {
    log(LogLevel::INFO, message, file, line);
}

void Logger::warn(const std::string& message, const char* file, int line) {
    log(LogLevel::WARN, message, file, line);
}

void Logger::error(const std::string& message, const char* file, int line) {
    log(LogLevel::ERROR, message, file, line);
}

void Logger::fatal(const std::string& message, const char* file, int line) {
    log(LogLevel::FATAL, message, file, line);
}

} // namespace hcs
