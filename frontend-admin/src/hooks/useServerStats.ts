import { useState, useEffect, useCallback } from 'react'

export interface ServerStats {
  status: string
  uptime: number
  start_time: string
  connections: {
    current: number
    total: number
    active: number
    bytes_received: number
    bytes_sent: number
    pooled: number
    pool_hits: number
    pool_misses: number
  }
  thread_pool: {
    total: number
    busy: number
    queue_size: number
    completed_tasks?: number
    idle?: number
  }
  memory_pool: {
    total_blocks: number
    allocated: number
    free: number
  }
  performance: {
    qps: number
    avg_response_ms: number
    success_rate: number
  }
  total_requests: number
  success_requests: number
  failed_requests: number
  qps_history?: number[]
  connection_history?: number[]
}

export interface DetailedStats {
  current: ServerStats
  qps_history: number[]
  connection_history: number[]
}

export function useServerStats(interval: number = 2000) {
  const [stats, setStats] = useState<ServerStats | null>(null)
  const [loading, setLoading] = useState(true)
  const [error, setError] = useState<string | null>(null)

  const fetchStats = useCallback(async () => {
    try {
      const response = await fetch('/api/stats')
      
      if (!response.ok) {
        throw new Error(`HTTP error! status: ${response.status}`)
      }
      
      const data: DetailedStats = await response.json()
      
      // 合并详细统计数据
      const mergedStats: ServerStats = {
        ...data.current,
        qps_history: data.qps_history || [],
        connection_history: data.connection_history || []
      }
      
      setStats(mergedStats)
      setError(null)
    } catch (err) {
      const errorMessage = err instanceof Error ? err.message : 'Failed to fetch stats'
      setError(errorMessage)
      console.error('Error fetching stats:', err)
    } finally {
      setLoading(false)
    }
  }, [])

  const refresh = useCallback(() => {
    setLoading(true)
    fetchStats()
  }, [fetchStats])

  useEffect(() => {
    fetchStats()
    
    const intervalId = setInterval(fetchStats, interval)
    
    return () => clearInterval(intervalId)
  }, [fetchStats, interval])

  return { stats, loading, error, refresh }
}

export async function sendTestRequest(message?: string): Promise<{
  success: boolean
  message: string
  processing_time_ms: number
}> {
  const response = await fetch('/api/test', {
    method: 'POST',
    headers: {
      'Content-Type': 'application/json',
    },
    body: message || '',
  })
  
  if (!response.ok) {
    throw new Error(`HTTP error! status: ${response.status}`)
  }
  
  return response.json()
}
