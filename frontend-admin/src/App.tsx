import { useState, useEffect, useCallback } from 'react'
import { RefreshCw, Server, Activity, Users, Clock, CheckCircle, XCircle, ArrowDownToLine, ArrowUpFromLine, Database } from 'lucide-react'
import StatsCard from './components/StatsCard'
import ConnectionChart from './components/ConnectionChart'
import QPSChart from './components/QPSChart'
import ThreadPoolStatus from './components/ThreadPoolStatus'
import MemoryPoolStatus from './components/MemoryPoolStatus'
import TestPanel from './components/TestPanel'
import { useServerStats } from './hooks/useServerStats'

function App() {
  const [refreshInterval, setRefreshInterval] = useState(2)
  const { stats, loading, error, refresh } = useServerStats(refreshInterval * 1000)
  const [lastUpdate, setLastUpdate] = useState<Date | null>(null)

  useEffect(() => {
    if (stats) {
      setLastUpdate(new Date())
    }
  }, [stats])

  const formatUptime = useCallback((seconds: number) => {
    const days = Math.floor(seconds / 86400)
    const hours = Math.floor((seconds % 86400) / 3600)
    const mins = Math.floor((seconds % 3600) / 60)
    const secs = seconds % 60
    
    if (days > 0) return `${days}d ${hours}h ${mins}m`
    if (hours > 0) return `${hours}h ${mins}m ${secs}s`
    if (mins > 0) return `${mins}m ${secs}s`
    return `${secs}s`
  }, [])

  const isOnline = stats?.status === 'running'

  const formatBytes = useCallback((bytes: number) => {
    if (bytes === 0) return '0 B'
    const k = 1024
    const sizes = ['B', 'KB', 'MB', 'GB']
    const i = Math.floor(Math.log(bytes) / Math.log(k))
    return parseFloat((bytes / Math.pow(k, i)).toFixed(2)) + ' ' + sizes[i]
  }, [])

  const getPoolHitRate = useCallback(() => {
    const hits = stats?.connections?.pool_hits || 0
    const misses = stats?.connections?.pool_misses || 0
    const total = hits + misses
    if (total === 0) return '100%'
    return ((hits / total) * 100).toFixed(1) + '%'
  }, [stats])

  return (
    <div className="min-h-screen bg-[#0f172a] p-6">
      {/* Header */}
      <header className="mb-8">
        <div className="flex items-center justify-between">
          <div className="flex items-center gap-4">
            <div className="p-3 bg-primary-500/20 rounded-xl">
              <Server className="w-8 h-8 text-primary-400" />
            </div>
            <div>
              <h1 className="text-2xl font-bold text-white">服务器监控</h1>
              <p className="text-slate-400 text-sm">High Concurrency Server Monitor</p>
            </div>
          </div>
          
          <div className="flex items-center gap-4">
            {/* 状态指示 */}
            <div className="flex items-center gap-2 px-4 py-2 bg-[#1e293b] rounded-lg border border-[#334155]">
              <span className={`w-2 h-2 rounded-full ${isOnline ? 'bg-green-500 animate-pulse-slow' : 'bg-red-500'}`}></span>
              <span className={`text-sm font-medium ${isOnline ? 'text-green-400' : 'text-red-400'}`}>
                {isOnline ? 'Online' : 'Offline'}
              </span>
            </div>
            
            {/* 刷新间隔选择 */}
            <select 
              value={refreshInterval}
              onChange={(e) => setRefreshInterval(Number(e.target.value))}
              className="px-3 py-2 bg-[#1e293b] border border-[#334155] rounded-lg text-white text-sm focus:outline-none focus:border-primary-500"
            >
              <option value={1}>1秒</option>
              <option value={2}>2秒</option>
              <option value={5}>5秒</option>
              <option value={10}>10秒</option>
            </select>
            
            {/* 手动刷新 */}
            <button 
              onClick={refresh}
              disabled={loading}
              className="p-2 bg-[#1e293b] border border-[#334155] rounded-lg hover:border-primary-500 transition-colors disabled:opacity-50"
            >
              <RefreshCw className={`w-5 h-5 text-slate-400 ${loading ? 'animate-spin' : ''}`} />
            </button>
          </div>
        </div>
        
        {/* 最后更新时间 */}
        {lastUpdate && (
          <p className="text-xs text-slate-500 mt-2">
            最后更新: {lastUpdate.toLocaleTimeString()}
          </p>
        )}
      </header>

      {/* Error Banner */}
      {error && (
        <div className="mb-6 p-4 bg-red-500/10 border border-red-500/30 rounded-lg flex items-center gap-3">
          <XCircle className="w-5 h-5 text-red-400" />
          <span className="text-red-400">{error}</span>
        </div>
      )}

      {/* Stats Cards - Row 1 */}
      <div className="grid grid-cols-1 md:grid-cols-2 lg:grid-cols-4 gap-4 mb-4">
        <StatsCard
          title="运行时间"
          value={stats ? formatUptime(stats.uptime) : '-'}
          icon={Clock}
          color="primary"
          subtitle={stats?.start_time || ''}
        />
        <StatsCard
          title="当前连接"
          value={stats?.connections?.current?.toLocaleString() || '0'}
          icon={Users}
          color="success"
          subtitle={`总计: ${stats?.connections?.total?.toLocaleString() || 0}`}
          trend={stats?.connections?.active ? `${stats.connections.active} 活跃` : undefined}
        />
        <StatsCard
          title="QPS"
          value={stats?.performance?.qps?.toFixed(1) || '0'}
          icon={Activity}
          color="warning"
          subtitle={`成功率: ${stats?.performance?.success_rate?.toFixed(1) || 100}%`}
        />
        <StatsCard
          title="平均响应"
          value={`${stats?.performance?.avg_response_ms?.toFixed(2) || '0'} ms`}
          icon={CheckCircle}
          color="info"
          subtitle={`请求: ${stats?.total_requests?.toLocaleString() || 0}`}
        />
      </div>

      {/* Stats Cards - Row 2: I/O & Pool Stats */}
      <div className="grid grid-cols-1 md:grid-cols-2 lg:grid-cols-4 gap-4 mb-6">
        <StatsCard
          title="接收数据"
          value={formatBytes(stats?.connections?.bytes_received || 0)}
          icon={ArrowDownToLine}
          color="success"
          subtitle="Total bytes received"
        />
        <StatsCard
          title="发送数据"
          value={formatBytes(stats?.connections?.bytes_sent || 0)}
          icon={ArrowUpFromLine}
          color="info"
          subtitle="Total bytes sent"
        />
        <StatsCard
          title="连接池命中"
          value={getPoolHitRate()}
          icon={Database}
          color="primary"
          subtitle={`池中: ${stats?.connections?.pooled || 0} 个`}
          trend={`${stats?.connections?.pool_hits || 0} 命中`}
        />
        <StatsCard
          title="内存池使用"
          value={`${stats?.memory_pool?.allocated || 0}`}
          icon={Server}
          color="warning"
          subtitle={`总计: ${stats?.memory_pool?.total_blocks || 0} 块`}
          trend={`${stats?.memory_pool?.free || 0} 空闲`}
        />
      </div>

      {/* Charts */}
      <div className="grid grid-cols-1 lg:grid-cols-2 gap-4 mb-6">
        <ConnectionChart data={stats?.connection_history || []} />
        <QPSChart data={stats?.qps_history || []} />
      </div>

      {/* Pool Status */}
      <div className="grid grid-cols-1 lg:grid-cols-2 gap-4 mb-6">
        <ThreadPoolStatus stats={stats?.thread_pool} />
        <MemoryPoolStatus stats={stats?.memory_pool} />
      </div>

      {/* Test Panel */}
      <TestPanel />
    </div>
  )
}

export default App
