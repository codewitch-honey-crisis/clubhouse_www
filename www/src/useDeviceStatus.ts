import { useEffect, useState } from 'react'
// Generated from include/interface.h by tools/buffers_gen_js.py (see gen_content.py)
import { webStatusRead } from './gen/interface_buffers.js'

export interface WebStatus {
  uptimeSeconds: number
  freeBytes: number
}

export type ConnectionState = 'connecting' | 'live' | 'offline'

// The device pushes a status frame every second; if we hear nothing for this
// long, assume the link is dead and reconnect.
const STALE_MS = 3500
const MAX_BACKOFF_MS = 10000

function socketUrl(): string {
  const proto = location.protocol === 'https:' ? 'wss:' : 'ws:'
  return `${proto}//${location.host}/ws`
}

export function useDeviceStatus() {
  const [status, setStatus] = useState<WebStatus | null>(null)
  const [state, setState] = useState<ConnectionState>('connecting')

  useEffect(() => {
    let ws: WebSocket | null = null
    let reconnectTimer: number | undefined
    let staleTimer: number | undefined
    let backoff = 500
    let disposed = false

    const armStale = () => {
      window.clearTimeout(staleTimer)
      staleTimer = window.setTimeout(() => ws?.close(), STALE_MS)
    }

    const connect = () => {
      if (disposed) return
      setState('connecting')
      ws = new WebSocket(socketUrl())
      ws.binaryType = 'arraybuffer'
      ws.onopen = () => {
        backoff = 500
        armStale()
      }
      ws.onmessage = (ev: MessageEvent) => {
        if (!(ev.data instanceof ArrayBuffer)) return
        const s = webStatusRead(ev.data) as WebStatus | null
        if (s) {
          setStatus(s)
          setState('live')
        }
        armStale()
      }
      ws.onclose = () => {
        window.clearTimeout(staleTimer)
        ws = null
        if (disposed) return
        setState('offline')
        reconnectTimer = window.setTimeout(connect, backoff)
        backoff = Math.min(backoff * 2, MAX_BACKOFF_MS)
      }
      ws.onerror = () => ws?.close()
    }

    connect()
    return () => {
      disposed = true
      window.clearTimeout(reconnectTimer)
      window.clearTimeout(staleTimer)
      ws?.close()
    }
  }, [])

  return { status, state }
}
