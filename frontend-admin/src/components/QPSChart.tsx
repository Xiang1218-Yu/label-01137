import { AreaChart, Area, XAxis, YAxis, CartesianGrid, Tooltip, ResponsiveContainer } from 'recharts'
import { Activity } from 'lucide-react'

interface QPSChartProps {
  data: number[]
}

export default function QPSChart({ data }: QPSChartProps) {
  const chartData = data.map((value, index) => ({
    time: index,
    qps: value,
  }))

  return (
    <div className="bg-[#1e293b] rounded-xl border border-[#334155] p-6">
      <div className="flex items-center justify-between mb-6">
        <div className="flex items-center gap-3">
          <div className="p-2 bg-green-500/10 rounded-lg">
            <Activity className="w-5 h-5 text-green-400" />
          </div>
          <div>
            <h3 className="text-lg font-semibold text-white">QPS 趋势</h3>
            <p className="text-xs text-slate-500">Queries Per Second</p>
          </div>
        </div>
        
        <div className="flex gap-2">
          {['1m', '5m'].map((period) => (
            <button
              key={period}
              className="px-3 py-1 text-xs font-medium text-slate-400 bg-[#0f172a] rounded hover:text-white transition-colors"
            >
              {period}
            </button>
          ))}
        </div>
      </div>
      
      <div className="h-64">
        {chartData.length > 0 ? (
          <ResponsiveContainer width="100%" height="100%">
            <AreaChart data={chartData}>
              <defs>
                <linearGradient id="qpsGradient" x1="0" y1="0" x2="0" y2="1">
                  <stop offset="5%" stopColor="#22c55e" stopOpacity={0.3}/>
                  <stop offset="95%" stopColor="#22c55e" stopOpacity={0}/>
                </linearGradient>
              </defs>
              <CartesianGrid strokeDasharray="3 3" stroke="#334155" />
              <XAxis 
                dataKey="time" 
                stroke="#64748b"
                tick={{ fill: '#64748b', fontSize: 12 }}
                tickLine={{ stroke: '#334155' }}
              />
              <YAxis 
                stroke="#64748b"
                tick={{ fill: '#64748b', fontSize: 12 }}
                tickLine={{ stroke: '#334155' }}
              />
              <Tooltip 
                contentStyle={{
                  backgroundColor: '#1e293b',
                  border: '1px solid #334155',
                  borderRadius: '8px',
                  color: '#f8fafc'
                }}
                labelStyle={{ color: '#94a3b8' }}
                formatter={(value: number) => [value.toFixed(2), 'QPS']}
              />
              <Area 
                type="monotone" 
                dataKey="qps" 
                stroke="#22c55e" 
                strokeWidth={2}
                fill="url(#qpsGradient)"
              />
            </AreaChart>
          </ResponsiveContainer>
        ) : (
          <div className="flex items-center justify-center h-full text-slate-500">
            暂无数据
          </div>
        )}
      </div>
    </div>
  )
}
