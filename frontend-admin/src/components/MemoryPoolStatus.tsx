import { HardDrive } from 'lucide-react'

interface MemoryPoolStatusProps {
  stats?: {
    total_blocks: number
    allocated: number
    free: number
  }
}

export default function MemoryPoolStatus({ stats }: MemoryPoolStatusProps) {
  const total = stats?.total_blocks || 0
  const allocated = stats?.allocated || 0
  const free = stats?.free || 0
  
  const usedPercent = total > 0 ? (allocated / total) * 100 : 0

  // 计算圆环图
  const radius = 60
  const circumference = 2 * Math.PI * radius
  const strokeDashoffset = circumference - (usedPercent / 100) * circumference

  return (
    <div className="bg-[#1e293b] rounded-xl border border-[#334155] p-6">
      <div className="flex items-center gap-3 mb-6">
        <div className="p-2 bg-cyan-500/10 rounded-lg">
          <HardDrive className="w-5 h-5 text-cyan-400" />
        </div>
        <div>
          <h3 className="text-lg font-semibold text-white">内存池状态</h3>
          <p className="text-xs text-slate-500">Memory Pool Status</p>
        </div>
      </div>
      
      <div className="flex items-center gap-8">
        {/* 圆环图 */}
        <div className="relative">
          <svg width="140" height="140" className="transform -rotate-90">
            {/* 背景圆环 */}
            <circle
              cx="70"
              cy="70"
              r={radius}
              fill="none"
              stroke="#0f172a"
              strokeWidth="12"
            />
            {/* 进度圆环 */}
            <circle
              cx="70"
              cy="70"
              r={radius}
              fill="none"
              stroke="url(#memoryGradient)"
              strokeWidth="12"
              strokeLinecap="round"
              strokeDasharray={circumference}
              strokeDashoffset={strokeDashoffset}
              className="transition-all duration-500"
            />
            <defs>
              <linearGradient id="memoryGradient" x1="0%" y1="0%" x2="100%" y2="0%">
                <stop offset="0%" stopColor="#06b6d4" />
                <stop offset="100%" stopColor="#22d3ee" />
              </linearGradient>
            </defs>
          </svg>
          {/* 中心文字 */}
          <div className="absolute inset-0 flex flex-col items-center justify-center">
            <span className="text-3xl font-bold font-mono text-white">{usedPercent.toFixed(0)}%</span>
            <span className="text-xs text-slate-500">已使用</span>
          </div>
        </div>
        
        {/* 详细数据 */}
        <div className="flex-1 space-y-4">
          <div className="flex items-center justify-between">
            <div className="flex items-center gap-2">
              <span className="w-3 h-3 rounded-full bg-cyan-400"></span>
              <span className="text-sm text-slate-400">总内存块</span>
            </div>
            <span className="text-lg font-mono text-white">{total.toLocaleString()}</span>
          </div>
          
          <div className="flex items-center justify-between">
            <div className="flex items-center gap-2">
              <span className="w-3 h-3 rounded-full bg-amber-400"></span>
              <span className="text-sm text-slate-400">已分配</span>
            </div>
            <span className="text-lg font-mono text-amber-400">{allocated.toLocaleString()}</span>
          </div>
          
          <div className="flex items-center justify-between">
            <div className="flex items-center gap-2">
              <span className="w-3 h-3 rounded-full bg-green-400"></span>
              <span className="text-sm text-slate-400">空闲</span>
            </div>
            <span className="text-lg font-mono text-green-400">{free.toLocaleString()}</span>
          </div>
        </div>
      </div>
    </div>
  )
}
