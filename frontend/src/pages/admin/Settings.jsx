import { useState } from 'react'
import { post } from '../../api.js'
import { Button, Card, Field, Loading, Message, useAction } from '../../parts.jsx'
import { useLive } from '../../session.jsx'

// Unix seconds to the value of a datetime-local field, in the time zone of this computer.
const toLocal = (seconds) => {
  if (!seconds) return ''
  const date = new Date(seconds * 1000)
  return new Date(date - date.getTimezoneOffset() * 60000).toISOString().slice(0, 16)
}
const toSeconds = (text) => (text ? Math.floor(new Date(text).getTime() / 1000) : 0)

export default function Settings() {
  const { data, error, reload } = useLive('/admin/settings')
  const [edits, setEdits] = useState({}) // only what the admin has changed on this page
  const [again, setAgain] = useState(false)
  const { run, busy, message } = useAction()
  if (!data) return <Loading error={error} />

  const values = { registrationOpen: data.registrationOpen, lockMode: data.lockMode, firstExamStart: data.firstExamStart }
  for (const one of data.settings) values[one.key] = one.value
  const edit = (key, value) => setEdits((old) => ({ ...old, [key]: value }))
  const valueOf = (key) => edits[key] ?? values[key]
  const changed = Object.keys(edits).filter((key) => String(edits[key]) !== String(values[key]))

  const save = async (event) => {
    event.preventDefault()
    const body = Object.fromEntries(changed.map((key) => [key, Number(edits[key])]))
    const result = await run(() => post('/admin/settings', body), 'The settings were saved. They apply from now on.')
    if (!result) return
    setAgain(result.generateAgain)
    await reload()
    setEdits({})
  }
  const toggle = (key, label, hint) => (
    <label className="flex items-start gap-3">
      <input type="checkbox" className="mt-1 size-4 accent-teal-700" checked={valueOf(key) === 1} onChange={(e) => edit(key, e.target.checked ? 1 : 0)} />
      <span>
        <span className="text-sm font-medium">{label}</span>
        <span className="block text-xs text-stone-500">{hint}</span>
      </span>
    </label>
  )
  return (
    <form onSubmit={save}>
      <Card title="Control panel" note="The server checks every limit, so the browser cannot go around them.">
        <div className="grid gap-x-6 gap-y-5 sm:grid-cols-2 lg:grid-cols-3">
          <Field
            label="First exam starts"
            hint="Leave empty to show Day 1, Day 2 and so on. The freeze window needs this date."
            type="datetime-local"
            value={toLocal(valueOf('firstExamStart'))}
            onChange={(e) => edit('firstExamStart', toSeconds(e.target.value))}
          />
          {data.settings.map((one) => (
            <Field
              key={one.key}
              label={one.label}
              hint={`${one.min} to ${one.max}${one.changesTimetable ? '. Generate again to use it.' : ''}`}
              type="number"
              required
              min={one.min}
              max={one.max}
              value={valueOf(one.key)}
              onChange={(e) => edit(one.key, e.target.value)}
            />
          ))}
          {toggle('registrationOpen', 'Students can sign up', 'Turn this off to stop new accounts.')}
          {toggle('lockMode', 'Lock mode', 'Nobody can change anything except these settings.')}
        </div>
        <div className="mt-6 space-y-3">
          {message}
          {again && <Message error>The current timetable was made with the old rules. Generate it again to use the new ones.</Message>}
          <Button type="submit" look="primary" disabled={busy || changed.length === 0}>Save changes</Button>
        </div>
      </Card>
    </form>
  )
}
