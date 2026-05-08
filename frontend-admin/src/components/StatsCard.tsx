import { LucideIcon } from 'lucide-react'

interface StatsCardProps {
  title: string
  value: string
  icon: LucideIcon
  color: 'primary' | 'success' | 'warning' | 'danger' | 'info'
  subtitle?: string
  trend?: string
}

const colorMap = {
  primary: {
    bg: 'bg-primary-500/10',
    text: 'text-primary-400',
    icon: 'text-primary-400',
  },
  success: {
    bg: 'bg-green-500/10',
    text: 'text-green-400',
    icon: 'text-green-400',
  },
  warning: {
    bg: 'bg-amber-500/10',
    text: 'text-amber-400',
    icon: 'text-amber-400',
  },
  danger: {
    bg: 'bg-red-500/10',
    text: 'text-red-400',
    icon: 'text-red-400',
  },
  info: {
    bg: 'bg-cyan-500/10',
    text: 'text-cyan-400',
    icon: 'text-cyan-400',
  },
}

export default function StatsCard({ title, value, icon: Icon, color, subtitle, trend }: StatsCardProps) {
  const colors = colorMap[color]
  
  return (
    <div className="bg-[#1e293b] rounded-xl border border-[#334155] p-6 hover:border-[#475569] transition-colors">
      <div className="flex items-start justify-between mb-4">
        <div className={`p-2 ${colors.bg} rounded-lg`}>
          <Icon className={`w-5 h-5 ${colors.icon}`} />
        </div>
        {trend && (
          <span className="text-xs font-medium text-green-400 bg-green-500/10 px-2 py-1 rounded">
            {trend}
          </span>
        )}
      </div>
      
      <div className="space-y-1">
        <p className="text-sm text-slate-400">{title}</p>
        <p className={`text-3xl font-bold font-mono ${colors.text}`}>{value}</p>
        {subtitle && (
          <p className="text-xs text-slate-500">{subtitle}</p>
        )}
      </div>
    </div>
  )
}
