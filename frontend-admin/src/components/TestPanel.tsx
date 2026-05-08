import { useState } from 'react'
import { Send, CheckCircle, XCircle, Loader2 } from 'lucide-react'
import { sendTestRequest } from '../hooks/useServerStats'

interface TestResult {
  success: boolean
  message: string
  processing_time_ms: number
  timestamp: Date
}

export default function TestPanel() {
  const [message, setMessage] = useState('')
  const [loading, setLoading] = useState(false)
  const [results, setResults] = useState<TestResult[]>([])

  const handleTest = async () => {
    setLoading(true)
    
    try {
      const result = await sendTestRequest(message || undefined)
      
      setResults(prev => [{
        ...result,
        timestamp: new Date()
      }, ...prev.slice(0, 9)])  // 保留最近10条
      
    } catch (err) {
      setResults(prev => [{
        success: false,
        message: err instanceof Error ? err.message : 'Request failed',
        processing_time_ms: 0,
        timestamp: new Date()
      }, ...prev.slice(0, 9)])
    } finally {
      setLoading(false)
    }
  }

  return (
    <div className="bg-[#1e293b] rounded-xl border border-[#334155] p-6">
      <div className="flex items-center gap-3 mb-6">
        <div className="p-2 bg-primary-500/10 rounded-lg">
          <Send className="w-5 h-5 text-primary-400" />
        </div>
        <div>
          <h3 className="text-lg font-semibold text-white">测试面板</h3>
          <p className="text-xs text-slate-500">Send test requests to the server</p>
        </div>
      </div>
      
      {/* 输入区域 */}
      <div className="flex gap-3 mb-6">
        <input
          type="text"
          value={message}
          onChange={(e) => setMessage(e.target.value)}
          placeholder="输入测试消息 (可选)"
          className="flex-1 px-4 py-3 bg-[#0f172a] border border-[#334155] rounded-lg text-white placeholder-slate-500 focus:outline-none focus:border-primary-500 transition-colors"
          onKeyDown={(e) => e.key === 'Enter' && handleTest()}
        />
        <button
          onClick={handleTest}
          disabled={loading}
          className="px-6 py-3 bg-primary-500 hover:bg-primary-600 disabled:bg-primary-500/50 text-white font-medium rounded-lg transition-colors flex items-center gap-2"
        >
          {loading ? (
            <Loader2 className="w-5 h-5 animate-spin" />
          ) : (
            <Send className="w-5 h-5" />
          )}
          发送
        </button>
      </div>
      
      {/* 结果列表 */}
      {results.length > 0 && (
        <div className="space-y-2 max-h-64 overflow-y-auto">
          {results.map((result, index) => (
            <div
              key={index}
              className={`flex items-center justify-between p-3 rounded-lg ${
                result.success ? 'bg-green-500/10' : 'bg-red-500/10'
              }`}
            >
              <div className="flex items-center gap-3">
                {result.success ? (
                  <CheckCircle className="w-5 h-5 text-green-400" />
                ) : (
                  <XCircle className="w-5 h-5 text-red-400" />
                )}
                <div>
                  <p className={`text-sm font-medium ${
                    result.success ? 'text-green-400' : 'text-red-400'
                  }`}>
                    {result.message}
                  </p>
                  <p className="text-xs text-slate-500">
                    {result.timestamp.toLocaleTimeString()}
                  </p>
                </div>
              </div>
              <div className="text-right">
                <p className="text-lg font-mono text-white">
                  {result.processing_time_ms.toFixed(2)} ms
                </p>
                <p className="text-xs text-slate-500">响应时间</p>
              </div>
            </div>
          ))}
        </div>
      )}
      
      {results.length === 0 && (
        <div className="text-center py-8 text-slate-500">
          点击发送按钮测试服务器响应
        </div>
      )}
    </div>
  )
}
