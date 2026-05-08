import { Cpu } from 'lucide-react'

interface ThreadPoolStatusProps {
  stats?: {
    total: number
    busy: number
    queue_size: number
    completed_tasks?: number
    idle?: number
  }
}

export default function ThreadPoolStatus({ stats }: ThreadPoolStatusProps) {
  const total = stats?.total || 0
  const busy = stats?.busy || 0
  const idle = stats?.idle ?? (total - busy)
  const queueSize = stats?.queue_size || 0
  const completedTasks = stats?.completed_tasks || 0
  
  const busyPercent = total > 0 ? (busy / total) * 100 : 0

  return (
    <div className="bg-[#1e293b] rounded-xl border border-[#334155] p-6">
      <div className="flex items-center gap-3 mb-6">
        <div className="p-2 bg-purple-500/10 rounded-lg">
          <Cpu className="w-5 h-5 text-purple-400" />
        </div>
        <div>
          <h3 className="text-lg font-semibold text-white">线程池状态</h3>
          <p className="text-xs text-slate-500">Thread Pool Status</p>
        </div>
      </div>
      
      {/* 进度条 */}
      <div className="mb-6">
        <div className="flex justify-between text-sm mb-2">
          <span className="text-slate-400">使用率</span>
          <span className="text-purple-400 font-mono">{busyPercent.toFixed(1)}%</span>
        </div>
        <div className="h-3 bg-[#0f172a] rounded-full overflow-hidden">
          <div 
            className="h-full bg-gradient-to-r from-purple-500 to-purple-400 rounded-full transition-all duration-500"
            style={{ width: `${busyPercent}%` }}
          />
        </div>
      </div>
      
      {/* 统计数据 */}
      <div className="grid grid-cols-2 gap-4">
        <div className="bg-[#0f172a] rounded-lg p-4">
          <p className="text-xs text-slate-500 mb-1">总线程</p>
          <p className="text-2xl font-bold font-mono text-white">{total}</p>
        </div>
        <div className="bg-[#0f172a] rounded-lg p-4">
          <p className="text-xs text-slate-500 mb-1">忙碌</p>
          <p className="text-2xl font-bold font-mono text-amber-400">{busy}</p>
        </div>
        <div className="bg-[#0f172a] rounded-lg p-4">
          <p className="text-xs text-slate-500 mb-1">空闲</p>
          <p className="text-2xl font-bold font-mono text-green-400">{idle}</p>
        </div>
        <div className="bg-[#0f172a] rounded-lg p-4">
          <p className="text-xs text-slate-500 mb-1">队列</p>
          <p className="text-2xl font-bold font-mono text-primary-400">{queueSize}</p>
        </div>
      </div>
      
      {/* 已完成任务 */}
      <div className="mt-4 pt-4 border-t border-[#334155]">
        <div className="flex justify-between items-center">
          <span className="text-sm text-slate-400">已完成任务</span>
          <span className="text-lg font-mono text-white">{completedTasks.toLocaleString()}</span>
        </div>
      </div>
    </div>
  )
}
