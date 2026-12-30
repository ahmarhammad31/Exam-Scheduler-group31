import { useEffect, useState } from 'react'
import { get, post } from '../../api.js'
import { Badge, Button, Card, Dialog, Empty, ExamList, Field, Loading, Select, useAction } from '../../parts.jsx'
import { useLive, useSession } from '../../session.jsx'

export default function Accounts() {
  const { data, error, reload } = useLive('/admin/accounts')
  if (!data) return <Loading error={error} />
  return (
    <div className="space-y-6">
      <StudentLookup />
      <NewTeacher teachers={data.teachersWithout} onDone={reload} />
      <AccountList accounts={data.accounts} onDone={reload} />
    </div>
  )
}

function StudentLookup() {
  const [text, setText] = useState('')
  const [list, setList] = useState([])
  const [student, setStudent] = useState(null)
  useEffect(() => {
    setStudent(null)
    if (!text.trim()) return setList([])
    let current = true
    const timer = setTimeout(() => get('/admin/students?q=' + encodeURIComponent(text.trim())).then((found) => current && setList(found), () => {}), 250)
    return () => {
      current = false
      clearTimeout(timer)
    }
  }, [text])
  const open = (rollNo) => get('/admin/student?rollNo=' + encodeURIComponent(rollNo)).then(setStudent, () => {})
  return (
    <Card title="Student timetable" note="Shows what this student sees.">
      <Field label="Roll number" placeholder="BSCS25" value={text} onChange={(e) => setText(e.target.value)} />
      {!student && list.length > 0 && (
        <ul className="mt-3 flex flex-wrap gap-2">
          {list.map((one) => (
            <li key={one.rollNo}>
              <Button onClick={() => open(one.rollNo)}>
                {one.rollNo} <span className="font-normal text-stone-500">{one.name}</span>
              </Button>
            </li>
          ))}
        </ul>
      )}
      {student && (
        <div className="mt-4">
          <p className="font-medium">
            {student.name}, {student.rollNo}
          </p>
          {student.version === 0 ? <Empty>Nothing has been published yet.</Empty> : <ExamList exams={student.exams} />}
        </div>
      )}
    </Card>
  )
}

function NewTeacher({ teachers, onDone }) {
  const [teacherId, setTeacherId] = useState('')
  const [password, setPassword] = useState('')
  const { run, busy, message } = useAction()
  const add = async (event) => {
    event.preventDefault()
    const body = { teacherId: Number(teacherId), password }
    if (await run(() => post('/admin/teachers', body), (result) => `The account was created. Username: ${result.username}`)) {
      setTeacherId('')
      setPassword('')
      onDone()
    }
  }
  return (
    <Card title="New teacher account" note="Students create their own account with their roll number.">
      <form onSubmit={add} className="grid items-end gap-4 sm:grid-cols-[1fr_1fr_auto]">
        <Select label="Teacher" required value={teacherId} onChange={(e) => setTeacherId(e.target.value)}>
          <option value="">Choose…</option>
          {teachers.map((one) => (
            <option key={one.id} value={one.id}>
              {one.name} ({one.department})
            </option>
          ))}
        </Select>
        <Field label="First password" type="password" autoComplete="new-password" required value={password} onChange={(e) => setPassword(e.target.value)} />
        <Button type="submit" look="primary" disabled={busy}>Create</Button>
      </form>
      <div className="mt-4">{message}</div>
    </Card>
  )
}

function AccountList({ accounts, onDone }) {
  const { user } = useSession()
  const [text, setText] = useState('')
  const [resetting, setResetting] = useState(null)
  const { run, busy, message } = useAction()
  const wanted = text.trim().toLowerCase()
  const shown = accounts.filter((one) => one.username.includes(wanted) || one.name.toLowerCase().includes(wanted))
  const setActive = async (one) => {
    if (await run(() => post('/admin/account-status', { id: one.id, active: !one.active }))) onDone()
  }
  return (
    <Card title={`Accounts (${accounts.length})`}>
      <Field label="Search" value={text} onChange={(e) => setText(e.target.value)} />
      <div className="mt-3">{message}</div>
      <ul className="mt-2 divide-y divide-stone-100 text-sm">
        {shown.slice(0, 50).map((one) => (
          <li key={one.id} className="flex flex-wrap items-center gap-x-4 gap-y-2 py-2.5">
            <span className="min-w-40 flex-1">
              <span className="font-medium">{one.username}</span> <span className="text-stone-500">{one.name !== one.username && one.name}</span>
            </span>
            {!one.active && <Badge color="red">disabled</Badge>}
            {one.active && !one.linked && one.role !== 'admin' && <Badge color="amber">not in this semester</Badge>}
            <Badge>{one.role}</Badge>
            <Button onClick={() => setResetting(one)}>New password</Button>
            <Button disabled={busy || one.id === user.id} onClick={() => setActive(one)}>{one.active ? 'Disable' : 'Enable'}</Button>
          </li>
        ))}
      </ul>
      {shown.length === 0 && <Empty>No account matches.</Empty>}
      {shown.length > 50 && <p className="mt-2 text-sm text-stone-500">Only the first 50 are shown.</p>}
      {resetting && <ResetDialog account={resetting} onClose={() => setResetting(null)} />}
    </Card>
  )
}

function ResetDialog({ account, onClose }) {
  const [password, setPassword] = useState('')
  const { run, busy, message } = useAction()
  const save = async (event) => {
    event.preventDefault()
    if (await run(() => post('/admin/reset-password', { id: account.id, password }), 'The password was changed and the user was logged out.')) setPassword('')
  }
  return (
    <Dialog title={`New password for ${account.username}`} onClose={onClose}>
      <form className="space-y-4" onSubmit={save}>
        <Field label="New password" hint="8 to 72 characters, with a letter and a digit" type="password" autoComplete="new-password" required value={password} onChange={(e) => setPassword(e.target.value)} />
        {message}
        <Button type="submit" look="primary" disabled={busy}>Save password</Button>
      </form>
    </Dialog>
  )
}
