import { useEffect, useState } from 'react'
// Generated from include/interface.h by tools/buffers_gen_js.py (see gen_content.py)
import { webStatusRead } from './gen/interface_buffers.js'

export interface WebStatus {
  uptimeSeconds: number
  freeBytes: number
  wsClients: number
}

export type ConnectionState = 'connecting' | 'live' | 'offline'

// The device pushes a status frame every second. If nothing arrives for this
// long, it's considered gone (powered off, out of range, crashed...).
const STALE_MS = 3000
// A connect attempt to a device that is switched off can hang for 20+ s
// before the browser gives up, so time it out ourselves.
const CONNECT_TIMEOUT_MS = 3000
const MIN_BACKOFF_MS = 500
const MAX_BACKOFF_MS = 5000

function defaultUrl(): string {
  const proto = location.protocol === 'https:' ? 'wss:' : 'ws:'
  return `${proto}//${location.host}/ws`
}

/**
 * Keeps a WebSocket to the device open, reconnecting as needed.
 * Plain function (no React) so it can be tested on its own; returns a dispose function.
 *
 * Note: a dead peer never sends a TCP FIN/RST, so the browser can't tell the
 * link is gone. ws.close() then just waits in CLOSING state and onclose may
 * not fire for minutes. So when the watchdog fires we drop the socket's handlers,
 * report offline right away, and start a fresh connection without waiting.
 */
export function watchDevice(
  onStatus: (s: WebStatus) => void,
  onState: (s: ConnectionState) => void,
  url: string = defaultUrl(),
): () => void {
  let ws: WebSocket | null = null
  let watchdog: ReturnType<typeof setTimeout> | undefined
  let reconnectTimer: ReturnType<typeof setTimeout> | undefined
  let backoff = MIN_BACKOFF_MS
  let disposed = false

  const abandon = (sock: WebSocket) => {
    sock.onopen = sock.onmessage = sock.onclose = sock.onerror = null
    try {
      sock.close()
    } catch {
      // already closed
    }
  }

  const armWatchdog = (ms: number) => {
    clearTimeout(watchdog)
    watchdog = setTimeout(lost, ms)
  }

  // called for a timeout, an error or a close: all mean "not connected"
  const lost = () => {
    clearTimeout(watchdog)
    if (ws) {
      abandon(ws)
      ws = null
    }
    if (disposed) return
    onState('offline')
    clearTimeout(reconnectTimer)
    reconnectTimer = setTimeout(connect, backoff)
    backoff = Math.min(backoff * 2, MAX_BACKOFF_MS)
  }

  const connect = () => {
    if (disposed) return
    // state is left alone here: "connecting" on first load, "offline" while
    // retrying after a drop, so the label doesn't flicker on every attempt
    const sock = new WebSocket(url)
    ws = sock
    sock.binaryType = 'arraybuffer'
    armWatchdog(CONNECT_TIMEOUT_MS)
    // the device sends a frame as soon as it accepts, so the stale timer covers
    // the time from open to the first frame too
    sock.onopen = () => armWatchdog(STALE_MS)
    sock.onmessage = (ev: MessageEvent) => {
      if (!(ev.data instanceof ArrayBuffer)) return
      const s = webStatusRead(ev.data) as WebStatus | null
      if (!s) return
      armWatchdog(STALE_MS)
      backoff = MIN_BACKOFF_MS
      onStatus(s)
      onState('live')
    }
    sock.onclose = lost
    sock.onerror = lost
  }

  connect()
  return () => {
    disposed = true
    clearTimeout(watchdog)
    clearTimeout(reconnectTimer)
    if (ws) abandon(ws)
    ws = null
  }
}

export function useDeviceStatus() {
  const [status, setStatus] = useState<WebStatus | null>(null)
  const [state, setState] = useState<ConnectionState>('connecting')
  useEffect(() => watchDevice(setStatus, setState), [])
  return { status, state }
}