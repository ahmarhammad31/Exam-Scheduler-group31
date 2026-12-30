import { useState } from 'react'
import { post } from '../../api.js'
import { Button, Card, Empty, Field, Loading, useAction } from '../../parts.jsx'
import { useLive } from '../../session.jsx'
import { count, dateTime } from '../../time.js'

const FILES = [
  ['rooms', 'name, building, capacity'],
  ['invigilators', 'name, department'],
  ['students', 'roll_no, name, programme'],
  ['courses', 'code, name, department, programme, teacher, duration_minutes'],
  ['enrolments', 'roll_no, course_code'],
]

export default function Data({ overview }) {
  return (
    <div className="space-y-6">
      <Import hasData={overview.courses > 0} />
      <Archives />
    </div>
  )
}

function Import({ hasData }) {
  const [files, setFiles] = useState({})
  const [errors, setErrors] = useState(null)
  const { run, busy, message } = useAction()
  const ready = FILES.every(([name]) => files[name])

  const choose = (list) => {
    const next = { ...files }
    for (const file of list) {
      const match = FILES.find(([name]) => file.name.toLowerCase().includes(name.slice(0, -1)))
      if (match) next[match[0]] = file
    }
    setFiles(next)
    setErrors(null)
  }
  const send = async () => {
    if (hasData && !window.confirm('Replace all data? The timetable, the requests and the published versions are removed. Archive the semester first if you want to keep it.')) return
    setErrors(null)
    // One upload with all files one after another. The server needs the length of each.
    const sizes = FILES.map(([name]) => `${name}=${files[name].size}`).join('&')
    const body = new Blob(FILES.map(([name]) => files[name]))
    const result = await run(() => post('/admin/import?' + sizes, body), (answer) => (answer.ok ? 'The data was imported. You can generate the timetable now.' : ''))
    if (result && !result.ok) setErrors(result)
  }
  return (
    <Card title="Import data" note="Choose all five CSV files. Nothing is changed if one row is wrong.">
      <input
        type="file"
        multiple
        accept=".csv,text/csv"
        aria-label="CSV files"
        onChange={(e) => choose(e.target.files)}
        className="block text-sm file:mr-3 file:rounded-lg file:border file:border-solid file:border-stone-300 file:bg-white file:px-3.5 file:py-2 file:font-medium"
      />
      <ul className="my-4 divide-y divide-stone-100 text-sm">
        {FILES.map(([name, columns]) => (
          <li key={name} className="flex flex-wrap gap-x-4 py-2">
            <span className="w-32 font-medium">{name}.csv</span>
            <span className="flex-1 text-stone-500">{columns}</span>
            <span className={files[name] ? 'text-emerald-700' : 'text-stone-400'}>{files[name] ? files[name].name : 'missing'}</span>
          </li>
        ))}
      </ul>
      <div className="space-y-4">
        {message}
        {errors && (
          <div role="alert" className="rounded-lg bg-red-50 p-4 text-sm text-red-800">
            <p className="font-medium">Nothing was imported. {count(errors.errorCount, 'row')} must be corrected:</p>
            <ul className="mt-2 list-disc pl-5">
              {errors.errors.map((error) => (
                <li key={error}>{error}</li>
              ))}
            </ul>
            {errors.errorCount > errors.errors.length && <p className="mt-2">Only the first {errors.errors.length} are listed.</p>}
          </div>
        )}
        <Button look="primary" disabled={!ready || busy} onClick={send}>
          {busy ? 'Importing…' : 'Import'}
        </Button>
      </div>
    </Card>
  )
}

const size = (bytes) => `${Math.max(1, Math.round(bytes / 1024)).toLocaleString()} KB`

function Archives() {
  const { data, error, reload } = useLive('/admin/archives')
  const [name, setName] = useState('')
  const { run, busy, message } = useAction()
  const add = async (event) => {
    event.preventDefault()
    if (await run(() => post('/admin/archives', { name: name.trim() }), 'The semester was archived.')) {
      setName('')
      reload()
    }
  }
  const restore = (one) => {
    if (window.confirm(`Bring back “${one.name}”? It replaces the current data, settings and timetable.`))
      run(() => post('/admin/restore-archive', { id: one.id }), `“${one.name}” was restored. Publish to show it to everybody.`)
  }
  return (
    <Card title="Archive" note="Keeps a finished semester in a compressed file (Huffman coding).">
      <form onSubmit={add} className="flex flex-wrap items-end gap-3">
        <Field label="Name" placeholder="Fall 2026" maxLength={47} required value={name} onChange={(e) => setName(e.target.value)} />
        <Button type="submit" disabled={busy}>Archive current semester</Button>
      </form>
      <div className="mt-4 space-y-2">
        {message}
        {!data ? (
          <Loading error={error} />
        ) : data.length === 0 ? (
          <Empty>No semester has been archived.</Empty>
        ) : (
          <ul className="divide-y divide-stone-100 text-sm">
            {data.map((one) => (
              <li key={one.id} className="flex flex-wrap items-center gap-x-4 gap-y-1 py-2.5">
                <span className="flex-1 font-medium">{one.name}</span>
                <span className="text-stone-500">{dateTime(one.createdAt)}</span>
                <span className="text-stone-500">
                  {size(one.originalSize)} → {size(one.compressedSize)} ({Math.round(100 - (one.compressedSize / one.originalSize) * 100)}% smaller)
                </span>
                <Button disabled={busy} onClick={() => restore(one)}>Restore</Button>
              </li>
            ))}
          </ul>
        )}
      </div>
    </Card>
  )
}
