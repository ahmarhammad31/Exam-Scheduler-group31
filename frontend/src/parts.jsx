import { useEffect, useRef, useState } from 'react'
import { dayName, slotName, timeName } from './time.js'
import { useSession } from './session.jsx'

export function Button({ look = 'normal', className = '', ...rest }) {
  const looks = {
    primary: 'bg-teal-700 text-white hover:bg-teal-800',
    normal: 'border border-stone-300 bg-white text-stone-700 hover:bg-stone-50',
    danger: 'border border-red-200 bg-white text-red-700 hover:bg-red-50',
  }
  return (
    <button
      type="button"
      className={`rounded-lg px-3.5 py-2 text-sm font-medium transition-colors disabled:opacity-50 ${looks[look]} ${className}`}
      {...rest}
    />
  )
}

export function Card({ title, note, action, children, className = '' }) {
  return (
    <section className={`rounded-xl border border-stone-200 bg-white p-5 ${className}`}>
      {(title || action) && (
        <div className="mb-4 flex flex-wrap items-start justify-between gap-3">
          <div>
            <h2 className="font-semibold">{title}</h2>
            {note && <p className="mt-0.5 text-sm text-stone-500">{note}</p>}
          </div>
          {action}
        </div>
      )}
      {children}
    </section>
  )
}

export function Field({ label, hint, ...rest }) {
  return (
    <label className="block">
      <span className="text-sm font-medium text-stone-700">{label}</span>
      <input
        className="mt-1 block w-full rounded-lg border border-stone-300 bg-white px-3 py-2 text-sm disabled:bg-stone-100"
        {...rest}
      />
      {hint && <span className="mt-1 block text-xs text-stone-500">{hint}</span>}
    </label>
  )
}

export function Select({ label, children, ...rest }) {
  return (
    <label className="block">
      <span className="text-sm font-medium text-stone-700">{label}</span>
      <select className="mt-1 block w-full rounded-lg border border-stone-300 bg-white px-3 py-2 text-sm" {...rest}>
        {children}
      </select>
    </label>
  )
}

export function Badge({ color = 'gray', children }) {
  const colors = {
    gray: 'bg-stone-100 text-stone-600',
    green: 'bg-emerald-100 text-emerald-800',
    amber: 'bg-amber-100 text-amber-900',
    red: 'bg-red-100 text-red-800',
  }
  return <span className={`inline-block rounded-md px-2 py-0.5 text-xs font-medium whitespace-nowrap ${colors[color]}`}>{children}</span>
}

export function Message({ error, children }) {
  if (!children) return null
  return (
    <p
      role={error ? 'alert' : 'status'}
      className={`rounded-lg px-3.5 py-2.5 text-sm ${error ? 'bg-red-50 text-red-800' : 'bg-emerald-50 text-emerald-800'}`}
    >
      {children}
    </p>
  )
}

export const Empty = ({ children }) => <p className="py-6 text-center text-sm text-stone-500">{children}</p>

// What a page shows before its data has arrived.
export function Loading({ error }) {
  return error ? <Message error>{error}</Message> : <Empty>Loading…</Empty>
}

// Runs a change on the server. Shows its result, and blocks the buttons in the meantime.
export function useAction() {
  const [state, setState] = useState({ busy: false, error: '', done: '' })
  const run = async (action, success = '') => {
    setState({ busy: true, error: '', done: '' })
    try {
      const result = await action()
      setState({ busy: false, error: '', done: typeof success === 'function' ? success(result) : success })
      return result ?? true
    } catch (error) {
      setState({ busy: false, error: error.message, done: '' })
      return null
    }
  }
  const message = <Message error={!!state.error}>{state.error || state.done}</Message>
  return { run, busy: state.busy, message }
}

export function Dialog({ title, onClose, children }) {
  const box = useRef(null)
  useEffect(() => {
    box.current.showModal()
  }, [])
  return (
    <dialog
      ref={box}
      onClose={onClose}
      onClick={(event) => event.target === box.current && box.current.close()}
      className="m-auto w-[min(34rem,calc(100vw-2rem))] rounded-xl p-0 backdrop:bg-stone-900/40"
    >
      <div className="p-5">
        <div className="mb-4 flex items-start justify-between gap-4">
          <h2 className="text-lg font-semibold">{title}</h2>
          <button type="button" aria-label="Close" className="px-1 text-xl leading-none text-stone-400 hover:text-stone-700" onClick={() => box.current.close()}>
            ×
          </button>
        </div>
        {children}
      </div>
    </dialog>
  )
}

export const roomNames = (exam) => exam.rooms.map((room) => `${room.name} (${room.building})`).join(', ')

// A list of exams in date order. Changed exams are highlighted. `aside` adds something on the right.
export function ExamList({ exams, aside, showStudents }) {
  const { period } = useSession()
  return (
    <ul className="divide-y divide-stone-100">
      {exams.map((exam, i) => (
        <li key={`${exam.id}-${i}`} className={`flex flex-wrap items-center gap-x-5 gap-y-1 px-2 py-3 ${exam.changed ? 'rounded-lg bg-amber-50' : ''}`}>
          <div className="w-44 shrink-0 text-sm">
            <p className="font-medium">{exam.time ? dayName(period, exam.time.day) : 'Not scheduled yet'}</p>
            {exam.time && <p className="text-stone-500">{slotName(period, exam.time.slot, exam.time.day)}</p>}
          </div>
          <div className="min-w-48 flex-1">
            <p className="font-medium">
              {exam.code} <span className="font-normal text-stone-600">{exam.name}</span>
            </p>
            <p className="text-sm text-stone-500">
              {exam.time ? roomNames(exam) : exam.teacher}
              {showStudents && ` · ${exam.students} students`}
            </p>
          </div>
          {exam.changed && (
            <div className="text-right text-xs text-amber-900">
              <Badge color="amber">Changed</Badge>
              <p className="mt-1">{exam.oldTime !== undefined ? `Was: ${timeName(period, exam.oldTime)}` : 'New room'}</p>
            </div>
          )}
          {aside?.(exam)}
        </li>
      ))}
    </ul>
  )
}

// Day by slot. `cell(day, slot)` draws the content.
export function Grid({ cell }) {
  const { period } = useSession()
  const days = Array.from({ length: period.days }, (_, day) => day)
  const slots = Array.from({ length: period.slots }, (_, slot) => slot)
  return (
    <div className="overflow-x-auto">
      <table className="w-full min-w-[44rem] table-fixed border-collapse text-sm">
        <thead>
          <tr>
            <th className="w-28 p-2 text-left font-medium text-stone-500">Day</th>
            {slots.map((slot) => (
              <th key={slot} className="p-2 text-left font-medium text-stone-500">
                {slotName(period, slot)}
              </th>
            ))}
          </tr>
        </thead>
        <tbody>
          {days.map((day) => (
            <tr key={day} className="border-t border-stone-200 align-top">
              <th className="p-2 text-left font-medium">{dayName(period, day)}</th>
              {slots.map((slot) => (
                <td key={slot} className="p-2">
                  {cell(day, slot)}
                </td>
              ))}
            </tr>
          ))}
        </tbody>
      </table>
    </div>
  )
}
