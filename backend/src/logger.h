#ifndef LOGGER_H
#define LOGGER_H

#include <string>
#include <mutex>
#include <fstream>
#include <iostream>
#include <sstream>
#include <chrono>
#include <iomanip>
#include <memory>

namespace hcs {

/**
 * 日志级别
 */
enum class LogLevel {
    DEBUG = 0,
    INFO = 1,
    WARN = 2,
    ERROR = 3,
    FATAL = 4
};

/**
 * 线程安全的日志系统
 * 支持控制台和文件输出
 */
class Logger {
public:
    // 单例模式
    static Logger& getInstance();
    
    // 禁止拷贝和赋值
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;
    
    // 设置日志级别
    void setLevel(LogLevel level);
    LogLevel getLevel() const;
    
    // 设置是否输出到控制台
    void setConsoleOutput(bool enabled);
    
    // 设置日志文件
    bool setLogFile(const std::string& filename);
    
    // 日志输出
    void log(LogLevel level, const std::string& message, 
             const char* file = nullptr, int line = 0);
    
    // 便捷方法
    void debug(const std::string& message, const char* file = nullptr, int line = 0);
    void info(const std::string& message, const char* file = nullptr, int line = 0);
    void warn(const std::string& message, const char* file = nullptr, int line = 0);
    void error(const std::string& message, const char* file = nullptr, int line = 0);
    void fatal(const std::string& message, const char* file = nullptr, int line = 0);

private:
    Logger();
    ~Logger();
    
    std::string levelToString(LogLevel level) const;
    std::string getTimestamp() const;
    std::string formatMessage(LogLevel level, const std::string& message,
                              const char* file, int line) const;
    
    LogLevel level_;
    bool consoleOutput_;
    std::ofstream fileStream_;
    mutable std::mutex mutex_;
};

// 便捷宏定义
#define LOG_DEBUG(msg) hcs::Logger::getInstance().debug(msg, __FILE__, __LINE__)
#define LOG_INFO(msg)  hcs::Logger::getInstance().info(msg, __FILE__, __LINE__)
#define LOG_WARN(msg)  hcs::Logger::getInstance().warn(msg, __FILE__, __LINE__)
#define LOG_ERROR(msg) hcs::Logger::getInstance().error(msg, __FILE__, __LINE__)
#define LOG_FATAL(msg) hcs::Logger::getInstance().fatal(msg, __FILE__, __LINE__)

} // namespace hcs

#endif // LOGGER_H
