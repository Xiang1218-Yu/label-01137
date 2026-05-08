#!/usr/bin/env python3
"""
高并发压力测试脚本 (纯标准库版本)
使用多进程+多线程实现并发测试

使用方法:
    python3 stress_test.py [--concurrency 100] [--requests 1000] [--url URL]

注意:
    - 并发数建议设置在合理范围内 (推荐 50-500)
    - 过高的并发数会导致客户端内存压力过大
    - 对于 10000+ 并发测试，建议使用专业工具:
      * wrk: https://github.com/wg/wrk
      * hey: https://github.com/rakyll/hey
      * locust: https://locust.io/
      * 或使用 asyncio + aiohttp (见文档)
"""

import argparse
import time
import json
import sys
import urllib.request
import urllib.error
from concurrent.futures import ThreadPoolExecutor, as_completed
from dataclasses import dataclass, field
from typing import List
from statistics import mean, median
from collections import Counter
import threading
import warnings

MAX_SAFE_CONCURRENCY = 2000
RECOMMENDED_MAX_CONCURRENCY = 500


@dataclass
class RequestResult:
    success: bool
    status_code: int
    response_time: float  # 毫秒
    error: str = ""


@dataclass
class TestStats:
    total_requests: int = 0
    success_count: int = 0
    fail_count: int = 0
    response_times: List[float] = field(default_factory=list)
    status_codes: Counter = field(default_factory=Counter)
    errors: List[str] = field(default_factory=list)
    start_time: float = 0
    end_time: float = 0
    lock: threading.Lock = field(default_factory=threading.Lock)
    
    @property
    def duration(self) -> float:
        return self.end_time - self.start_time
    
    @property
    def qps(self) -> float:
        if self.duration > 0:
            return self.success_count / self.duration
        return 0
    
    @property
    def success_rate(self) -> float:
        if self.total_requests > 0:
            return (self.success_count / self.total_requests) * 100
        return 0
    
    @property
    def avg_response_time(self) -> float:
        if self.response_times:
            return mean(self.response_times)
        return 0
    
    @property
    def p50(self) -> float:
        if self.response_times:
            return median(self.response_times)
        return 0
    
    @property
    def p95(self) -> float:
        if self.response_times:
            sorted_times = sorted(self.response_times)
            idx = int(len(sorted_times) * 0.95)
            return sorted_times[min(idx, len(sorted_times)-1)]
        return 0
    
    @property
    def p99(self) -> float:
        if self.response_times:
            sorted_times = sorted(self.response_times)
            idx = int(len(sorted_times) * 0.99)
            return sorted_times[min(idx, len(sorted_times)-1)]
        return 0


class StressTest:
    def __init__(self, url: str, concurrency: int, total_requests: int):
        self.url = url
        self.concurrency = concurrency
        self.total_requests = total_requests
        self.stats = TestStats()
        self.completed = 0
        self.completed_lock = threading.Lock()
        
    def send_request(self, request_id: int) -> RequestResult:
        """发送单个请求"""
        payload = json.dumps({
            "worker": request_id % self.concurrency,
            "request": request_id,
            "timestamp": int(time.time() * 1000000)
        }).encode('utf-8')
        
        start = time.perf_counter()
        try:
            req = urllib.request.Request(
                self.url,
                data=payload,
                headers={'Content-Type': 'application/json'},
                method='POST'
            )
            with urllib.request.urlopen(req, timeout=30) as response:
                response.read()
                elapsed = (time.perf_counter() - start) * 1000  # 转换为毫秒
                return RequestResult(
                    success=(response.status == 200 or response.status == 201),
                    status_code=response.status,
                    response_time=elapsed
                )
        except urllib.error.HTTPError as e:
            elapsed = (time.perf_counter() - start) * 1000
            return RequestResult(
                success=False,
                status_code=e.code,
                response_time=elapsed,
                error=f"HTTP {e.code}"
            )
        except urllib.error.URLError as e:
            elapsed = (time.perf_counter() - start) * 1000
            return RequestResult(
                success=False,
                status_code=0,
                response_time=elapsed,
                error=str(e.reason)
            )
        except Exception as e:
            elapsed = (time.perf_counter() - start) * 1000
            return RequestResult(
                success=False,
                status_code=0,
                response_time=elapsed,
                error=str(e)
            )
    
    def worker(self, request_id: int) -> RequestResult:
        """工作函数"""
        result = self.send_request(request_id)
        
        with self.stats.lock:
            self.stats.total_requests += 1
            self.stats.response_times.append(result.response_time)
            self.stats.status_codes[result.status_code] += 1
            
            if result.success:
                self.stats.success_count += 1
            else:
                self.stats.fail_count += 1
                if result.error:
                    self.stats.errors.append(result.error)
        
        with self.completed_lock:
            self.completed += 1
        
        return result
    
    def print_progress(self):
        """打印进度条"""
        progress = self.completed / self.total_requests
        bar_length = 40
        filled = int(bar_length * progress)
        bar = '█' * filled + '░' * (bar_length - filled)
        percent = progress * 100
        sys.stdout.write(f'\r进度: [{bar}] {percent:5.1f}% ({self.completed}/{self.total_requests})')
        sys.stdout.flush()
    
    def run(self):
        """运行压力测试"""
        print("╔════════════════════════════════════════════════════════════╗")
        print("║           高并发服务器压力测试工具 (Python)                ║")
        print("╚════════════════════════════════════════════════════════════╝")
        print()
        print(f"测试参数:")
        print(f"  并发数:     \033[32m{self.concurrency}\033[0m")
        print(f"  总请求数:   \033[32m{self.total_requests}\033[0m")
        print(f"  目标URL:    \033[32m{self.url}\033[0m")
        print()
        
        if self.concurrency > RECOMMENDED_MAX_CONCURRENCY:
            estimated_memory = self.concurrency * 8  # 每个线程约 8MB
            print(f"\033[33m警告: 并发数 {self.concurrency} 超过推荐值 {RECOMMENDED_MAX_CONCURRENCY}")
            print(f"      过高的并发数可能导致客户端内存压力过大")
            print(f"      预计内存占用: ~{estimated_memory}MB ({estimated_memory / 1024:.1f}GB)")
            print(f"      建议: 对于 10000+ 并发测试，请使用专业工具如 wrk, hey 或 locust\033[0m")
            print()
        
        print("获取测试前统计...")
        try:
            with urllib.request.urlopen("http://localhost:8080/api/stats", timeout=5) as resp:
                before_stats = json.loads(resp.read().decode('utf-8'))
        except Exception as e:
            print(f"\033[31m错误: 无法连接到服务器 - {e}\033[0m")
            return
        
        print("开始压力测试...")
        print()
        
        self.stats.start_time = time.perf_counter()
        
        batch_size = min(self.concurrency * 10, 1000)
        
        with ThreadPoolExecutor(max_workers=self.concurrency) as executor:
            for batch_start in range(0, self.total_requests, batch_size):
                batch_end = min(batch_start + batch_size, self.total_requests)
                futures = []
                
                for i in range(batch_start, batch_end):
                    futures.append(executor.submit(self.worker, i))
                
                for future in as_completed(futures):
                    try:
                        future.result()
                    except Exception as e:
                        pass
                    
                    if self.completed % 100 == 0:
                        self.print_progress()
                
                self.print_progress()
        
        self.print_progress()
        print()
        
        self.stats.end_time = time.perf_counter()
        
        try:
            with urllib.request.urlopen("http://localhost:8080/api/stats", timeout=5) as resp:
                after_stats = json.loads(resp.read().decode('utf-8'))
        except:
            after_stats = {"current": {"connections": {}}}
        
        self.print_results(before_stats, after_stats)
    
    def format_bytes(self, bytes_val: int) -> str:
        """格式化字节数"""
        if bytes_val >= 1073741824:
            return f"{bytes_val / 1073741824:.2f} GB"
        elif bytes_val >= 1048576:
            return f"{bytes_val / 1048576:.2f} MB"
        elif bytes_val >= 1024:
            return f"{bytes_val / 1024:.2f} KB"
        return f"{bytes_val} B"
    
    def print_results(self, before_stats: dict, after_stats: dict):
        """打印测试结果"""
        print()
        print("╔════════════════════════════════════════════════════════════╗")
        print("║                      测试结果报告                          ║")
        print("╠════════════════════════════════════════════════════════════╣")
        print("║ \033[33m请求统计\033[0m                                                  ║")
        print(f"║   总请求数:        \033[32m{self.stats.total_requests}\033[0m")
        print(f"║   成功请求:        \033[32m{self.stats.success_count}\033[0m")
        print(f"║   失败请求:        \033[31m{self.stats.fail_count}\033[0m")
        print(f"║   成功率:          \033[32m{self.stats.success_rate:.2f}%\033[0m")
        print("╠════════════════════════════════════════════════════════════╣")
        print("║ \033[33m性能指标\033[0m                                                  ║")
        print(f"║   总耗时:          \033[32m{self.stats.duration:.2f}s\033[0m")
        print(f"║   QPS:             \033[32m{self.stats.qps:.2f}\033[0m req/s")
        print(f"║   平均响应时间:    \033[32m{self.stats.avg_response_time:.2f}ms\033[0m")
        print(f"║   P50响应时间:     \033[32m{self.stats.p50:.2f}ms\033[0m")
        print(f"║   P95响应时间:     \033[33m{self.stats.p95:.2f}ms\033[0m")
        print(f"║   P99响应时间:     \033[33m{self.stats.p99:.2f}ms\033[0m")
        
        # 响应时间分布
        if self.stats.response_times:
            print("╠════════════════════════════════════════════════════════════╣")
            print("║ \033[33m响应时间分布\033[0m                                              ║")
            ranges = [(0, 10), (10, 50), (50, 100), (100, 500), (500, 1000), (1000, float('inf'))]
            labels = ['< 10ms', '10-50ms', '50-100ms', '100-500ms', '500ms-1s', '> 1s']
            for (low, high), label in zip(ranges, labels):
                count = sum(1 for t in self.stats.response_times if low <= t < high)
                pct = (count / len(self.stats.response_times)) * 100
                bar = '█' * int(pct / 5)
                print(f"║   {label:12s}  {bar:20s} {pct:5.1f}% ({count})")
        
        # 数据传输统计
        try:
            before_conn = before_stats.get('current', {}).get('connections', {})
            after_conn = after_stats.get('current', {}).get('connections', {})
            bytes_recv = after_conn.get('bytes_received', 0) - before_conn.get('bytes_received', 0)
            bytes_sent = after_conn.get('bytes_sent', 0) - before_conn.get('bytes_sent', 0)
            pool_hits = after_conn.get('pool_hits', 0)
            pool_misses = after_conn.get('pool_misses', 0)
            
            print("╠════════════════════════════════════════════════════════════╣")
            print("║ \033[33m数据传输\033[0m                                                  ║")
            print(f"║   接收数据:        \033[32m{self.format_bytes(bytes_recv)}\033[0m")
            print(f"║   发送数据:        \033[32m{self.format_bytes(bytes_sent)}\033[0m")
            
            print("╠════════════════════════════════════════════════════════════╣")
            print("║ \033[33m连接池统计\033[0m                                                ║")
            print(f"║   池命中:          \033[32m{pool_hits}\033[0m")
            print(f"║   池未命中:        \033[33m{pool_misses}\033[0m")
            if pool_hits + pool_misses > 0:
                hit_rate = (pool_hits / (pool_hits + pool_misses)) * 100
                print(f"║   命中率:          \033[32m{hit_rate:.2f}%\033[0m")
        except:
            pass
        
        # 状态码分布
        if self.stats.status_codes:
            print("╠════════════════════════════════════════════════════════════╣")
            print("║ \033[33m状态码分布\033[0m                                                ║")
            for code, count in sorted(self.stats.status_codes.items()):
                color = '\033[32m' if 200 <= code < 300 else '\033[31m'
                print(f"║   HTTP {code}:        {color}{count}\033[0m")
        
        # 错误信息
        if self.stats.errors:
            print("╠════════════════════════════════════════════════════════════╣")
            print("║ \033[33m错误统计\033[0m                                                  ║")
            error_counts = Counter(self.stats.errors)
            for error, count in error_counts.most_common(5):
                print(f"║   {error[:30]:30s}: \033[31m{count}\033[0m")
        
        print("╚════════════════════════════════════════════════════════════╝")


def main():
    parser = argparse.ArgumentParser(description='高并发压力测试工具')
    parser.add_argument('-c', '--concurrency', type=int, default=100, 
                        help=f'并发数 (默认: 100, 最大: {MAX_SAFE_CONCURRENCY})')
    parser.add_argument('-n', '--requests', type=int, default=1000, help='总请求数 (默认: 1000)')
    parser.add_argument('-u', '--url', type=str, default='http://localhost:8080/api/test', help='目标URL')
    parser.add_argument('--force', action='store_true', 
                        help=f'允许超过最大安全并发数 {MAX_SAFE_CONCURRENCY}')
    
    args = parser.parse_args()
    
    if args.concurrency <= 0:
        print(f"\033[31m错误: 并发数必须大于 0\033[0m")
        sys.exit(1)
    
    if args.requests <= 0:
        print(f"\033[31m错误: 请求数必须大于 0\033[0m")
        sys.exit(1)
    
    if args.concurrency > MAX_SAFE_CONCURRENCY and not args.force:
        print(f"\033[31m错误: 并发数 {args.concurrency} 超过最大安全限制 {MAX_SAFE_CONCURRENCY}")
        print(f"      使用 --force 参数可强制使用，但可能导致客户端内存问题")
        print(f"      推荐使用 {RECOMMENDED_MAX_CONCURRENCY} 以下的并发数\033[0m")
        sys.exit(1)
    
    test = StressTest(
        url=args.url,
        concurrency=args.concurrency,
        total_requests=args.requests
    )
    
    test.run()


if __name__ == '__main__':
    main()


"""
================================================================================
异步版本示例 (需要安装 aiohttp: pip install aiohttp)
适用于 10000+ 并发测试，内存占用更低
================================================================================

import asyncio
import aiohttp
import time
from typing import List

async def send_request(session: aiohttp.ClientSession, url: str, request_id: int) -> dict:
    start = time.perf_counter()
    try:
        payload = {"request": request_id, "timestamp": int(time.time() * 1000000)}
        async with session.post(url, json=payload, timeout=aiohttp.ClientTimeout(total=30)) as resp:
            await resp.read()
            elapsed = (time.perf_counter() - start) * 1000
            return {"success": resp.status == 200, "status": resp.status, "time": elapsed}
    except Exception as e:
        elapsed = (time.perf_counter() - start) * 1000
        return {"success": False, "status": 0, "time": elapsed, "error": str(e)}

async def run_async_stress_test(url: str, concurrency: int, total_requests: int):
    connector = aiohttp.TCPConnector(limit=concurrency, limit_per_host=concurrency)
    async with aiohttp.ClientSession(connector=connector) as session:
        semaphore = asyncio.Semaphore(concurrency)
        
        async def bounded_request(request_id: int):
            async with semaphore:
                return await send_request(session, url, request_id)
        
        tasks = [bounded_request(i) for i in range(total_requests)]
        results = await asyncio.gather(*tasks)
        
        success = sum(1 for r in results if r["success"])
        print(f"成功: {success}/{total_requests}")

if __name__ == '__main__':
    asyncio.run(run_async_stress_test(
        url="http://localhost:8080/api/test",
        concurrency=10000,  # 可以安全使用 10000+ 并发
        total_requests=100000
    ))
"""
