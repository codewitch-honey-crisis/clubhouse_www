import espImage from './assets/esp_01.jpg'
import { formatBytes, formatUptime } from './format.ts'
import { useDeviceStatus } from './useDeviceStatus.ts'

const STATE_LABEL = {
  connecting: 'Connecting…',
  live: 'Live',
  offline: 'Offline – retrying',
} as const

export default function App() {
  const { status, state } = useDeviceStatus()
  return (
    <main className="card">
      <img src={espImage} alt="ESP-01 module" width={204} height={192} />
      <h1>Hello from the ESP-01</h1>
      <div className="stats">
        <div>
          <span>Uptime</span>
          <b>{status ? formatUptime(status.uptimeSeconds) : '—'}</b>
        </div>
        <div>
          <span>Used heap</span>
          <b>{status ? formatBytes(81920-status.freeBytes) : '—'}</b>
        </div>
        <div className="wide">
          <span>Live connections</span>
          <b>{status ? status.wsClients : '—'}</b>
        </div>
      </div>
      <p className={`conn conn-${state}`}>
        <i aria-hidden="true" />
        {STATE_LABEL[state]}
      </p>
    </main>
  )
}
