// The server numbers days and slots from 0. If the admin has set the date of the first exam, a time
// also has `start` in Unix seconds, and we show the real date.

const dateFormat = new Intl.DateTimeFormat(undefined, { weekday: 'short', day: 'numeric', month: 'short' })
const clockFormat = new Intl.DateTimeFormat(undefined, { hour: '2-digit', minute: '2-digit' })
const fullFormat = new Intl.DateTimeFormat(undefined, { day: 'numeric', month: 'short', hour: '2-digit', minute: '2-digit' })

export const startOf = (period, day, slot) =>
  period.firstExamStart === 0
    ? 0
    : period.firstExamStart + day * 86400 + slot * (period.slotHours * 60 + period.gapMinutes) * 60

export function dayName(period, day) {
  const start = startOf(period, day, 0)
  return start ? dateFormat.format(start * 1000) : `Day ${day + 1}`
}

export function slotName(period, slot, day = 0) {
  const start = startOf(period, day, slot)
  if (!start) return `Slot ${slot + 1}`
  return `${clockFormat.format(start * 1000)} – ${clockFormat.format((start + period.slotHours * 3600) * 1000)}`
}

export const timeName = (period, time) =>
  time ? `${dayName(period, time.day)}, ${slotName(period, time.slot, time.day)}` : 'Not scheduled'

export const dateTime = (seconds) => (seconds ? fullFormat.format(seconds * 1000) : '–')

export const count = (number, word) => `${number.toLocaleString()} ${word}${number === 1 ? '' : 's'}`
