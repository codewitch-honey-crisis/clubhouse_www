// Ports of update_time_fmt() / update_free_fmt() from the original firmware.
// Formatting now happens in the browser; the device only sends raw numbers.

function plural(n: number, unit: string): string {
  return `${n} ${unit}${n === 1 ? '' : 's'}`
}

export function formatUptime(totalSeconds: number): string {
  const hours = Math.floor(totalSeconds / 3600)
  const minutes = Math.floor((totalSeconds % 3600) / 60)
  const seconds = totalSeconds % 60
  let out = ''
  if (hours > 0) {
    out += plural(hours, 'hour')
  }
  if (minutes > 0) {
    if (out) out += seconds === 0 ? ' and ' : ', '
    out += plural(minutes, 'minute')
  }
  if (seconds > 0) {
    if (out) out += ' and '
    out += plural(seconds, 'second')
  }
  return out || '0 seconds'
}

export function formatBytes(bytes: number): string {
  if (bytes > 1024) {
    return `${(bytes / 1024).toFixed(2)} KB`
  }
  return plural(bytes, 'byte')
}
