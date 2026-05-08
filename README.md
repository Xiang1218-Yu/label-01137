# C++ 高并发服务器 + 状态监控

基于 **池化思想** 和 **epoll** 技术实现的高并发网络服务器，配套 React 状态监控页面。

## 1. How to Run

```bash
docker compose up --build -d
```

## 2. Services

| 服务 | URL | 说明 |
|------|-----|------|
| Backend API | http://localhost:8080 | C++ 高并发服务器 |
| Monitor UI | http://localhost:8081 | 状态监控页面 |

**API 端点:**
- `GET /api/status` - 服务器状态
- `GET /api/stats` - 详细统计
- `GET /api/pool/thread` - 线程池状态
- `GET /api/pool/memory` - 内存池状态
- `POST /api/test` - 测试请求

## 3. 测试账号

本项目无需登录认证，直接访问即可。

## 4. 题目内容

使用C++，利用池化思想和epoll技术，实现一个高并发服务器。实现一个简单的前端做服务器状态监控。

## 5. 高并发压力测试

项目提供了多个压力测试脚本，用于验证服务器的高并发处理能力。

### 快速测试 (推荐)

```bash
./scripts/quick_test.sh
```

包含基础功能测试 + 轻量压测 (100请求) + 中等压测 (500请求)。

### Python 压力测试

```bash
# 默认: 100并发, 1000请求
python3 scripts/stress_test.py

# 自定义参数: 200并发, 5000请求
python3 scripts/stress_test.py -c 200 -n 5000

# 指定目标URL
python3 scripts/stress_test.py -c 100 -n 1000 -u http://localhost:8080/api/test
```

**输出示例:**
- 请求统计: 总请求数、成功/失败数、成功率
- 性能指标: QPS、平均响应时间、P50/P95/P99
- 响应时间分布直方图
- 数据传输统计 (接收/发送字节)
- 连接池命中率

### Shell 压力测试

```bash
# 默认: 100并发, 1000请求
./scripts/benchmark.sh

# 自定义: 200并发, 5000请求
./scripts/benchmark.sh 200 5000
```

### 测试结果参考

| 并发数 | 请求数 | QPS | 平均响应 | 成功率 |
|--------|--------|-----|----------|--------|
| 100 | 1000 | ~150 | ~600ms | 100% |
| 200 | 2000 | ~200 | ~800ms | 100% |
| 500 | 5000 | ~250 | ~1.5s | 99%+ |

---

## 项目简介

本项目是一个完整的高并发 HTTP 服务器实现，展示了以下核心技术：

### 后端技术栈

- **C++17** - 现代 C++ 特性
- **epoll (ET 模式)** - Linux 高效 I/O 多路复用
- **线程池** - 预创建工作线程，任务队列分发
- **内存池** - 预分配内存块，减少动态分配开销
- **非阻塞 I/O** - 边缘触发配合非阻塞读写

### 前端技术栈

- **React 18** + TypeScript
- **Tailwind CSS** - 原子化 CSS
- **Recharts** - 数据可视化
- **Lucide Icons** - 图标库

### 架构设计

```
┌─────────────────────────────────────────────────────────┐
│                  Frontend (React)                        │
│     Dashboard + Charts + Thread/Memory Pool Status       │
└─────────────────────────┬───────────────────────────────┘
                          │ HTTP/JSON
                          ▼
┌─────────────────────────────────────────────────────────┐
│                C++ HTTP Server                           │
│  ┌──────────────────────────────────────────────────┐   │
│  │               Main Thread                         │   │
│  │           Epoll Event Loop                        │   │
│  │   - Accept connections                            │   │
│  │   - Dispatch read/write events                    │   │
│  └──────────────────────────────────────────────────┘   │
│                          │                               │
│                          ▼                               │
│  ┌──────────────────────────────────────────────────┐   │
│  │              Thread Pool                          │   │
│  │   [Worker] [Worker] [Worker] [Worker]             │   │
│  │         Process HTTP Requests                     │   │
│  └──────────────────────────────────────────────────┘   │
│                          │                               │
│                          ▼                               │
│  ┌──────────────────────────────────────────────────┐   │
│  │              Memory Pool                          │   │
│  │   [Small 1KB] [Medium 4KB] [Large 16KB]          │   │
│  └──────────────────────────────────────────────────┘   │
└─────────────────────────────────────────────────────────┘
```

## 项目结构

```
.
├── backend/                    # C++ 后端
│   ├── src/
│   │   ├── main.cpp           # 入口
│   │   ├── server.cpp/h       # 服务器主类
│   │   ├── epoll_manager.cpp/h # epoll 事件管理
│   │   ├── thread_pool.cpp/h  # 线程池
│   │   ├── memory_pool.cpp/h  # 内存池
│   │   ├── connection.cpp/h   # 连接管理
│   │   ├── http_handler.cpp/h # HTTP 处理
│   │   ├── stats_collector.cpp/h # 统计收集
│   │   └── logger.cpp/h       # 日志系统
│   ├── CMakeLists.txt
│   └── Dockerfile
│
├── frontend-admin/             # React 前端
│   ├── src/
│   │   ├── components/        # UI 组件
│   │   ├── hooks/             # React Hooks
│   │   ├── App.tsx
│   │   └── main.tsx
│   ├── package.json
│   └── Dockerfile
│
├── docker-compose.yml
└── docs/
    ├── Requirements.md        # 需求文档
    ├── Roadmap.md             # 开发路线图
    ├── DesignSpec.md          # 设计规范
    ├── AuditReport.md         # 审计报告
    └── SelfTestReport.md      # 自测报告
```

## 核心模块说明

### 1. 线程池 (Thread Pool)

- 预创建固定数量工作线程
- 基于条件变量的任务队列
- 支持优雅关闭

### 2. 内存池 (Memory Pool)

- 三级缓冲区：Small(1KB), Medium(4KB), Large(16KB)
- 预分配内存块，避免频繁 malloc/free
- 线程安全的分配/释放

### 3. Epoll 事件管理

- 边缘触发 (ET) 模式
- 非阻塞 I/O 操作
- 高效的事件分发

### 4. HTTP 处理

- 简化版 HTTP/1.1 协议支持
- 路由注册机制
- JSON 响应构建

## 性能目标

| 指标 | 目标 |
|------|------|
| 并发连接数 | ≥ 10,000 |
| 响应延迟 | < 10ms (p99) |
| 内存占用 | 稳定，无泄漏 |

## 冲突解决记录

| 时间 | 冲突描述 | AI 分析 | 用户决策 |
|------|----------|---------|----------|
| - | 暂无冲突 | - | - |

## License

MIT License
