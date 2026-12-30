import { useCallback, useEffect, useState } from 'react'
import { Navigate, Route, Routes } from 'react-router-dom'
import { get, post } from './api.js'
import { Session, usePoll } from './session.jsx'
import { Button, Dialog, Field, Loading, Message, useAction } from './parts.jsx'
import Login from './pages/Login.jsx'
import Student from './pages/Student.jsx'
import Teacher from './pages/Teacher.jsx'
import Admin from './pages/admin/Admin.jsx'

export default function App() {
  const [user, setUser] = useState(undefined) // undefined: not known yet, null: logged out
  const [period, setPeriod] = useState(null)
  const [error, setError] = useState('')
  const poll = usePoll(user, () => setUser(null))

  const reloadPeriod = useCallback(() => get('/info').then(setPeriod), [])
  useEffect(() => {
    reloadPeriod().catch((problem) => setError(problem.message))
    get('/me').then(setUser, () => setUser(null))
  }, [reloadPeriod])
  // The settings may have changed together with the data.
  useEffect(() => {
    if (poll && !poll.offline) reloadPeriod().catch(() => {})
  }, [poll, reloadPeriod])

  if (!period || user === undefined) return <div className="p-10"><Loading error={error} /></div>
  const home = user ? '/' + user.role : '/login'
  const only = (role, page) => (user?.role === role ? page : <Navigate to={home} replace />)

  return (
    <Session.Provider value={{ user, period, poll, setUser, reloadPeriod }}>
      {user && <Header user={user} onLogout={() => setUser(null)} />}
      <main className="mx-auto max-w-6xl px-4 py-6 sm:px-6">
        {user && poll?.offline && <div className="mb-4"><Message error>The server cannot be reached. Trying again…</Message></div>}
        {user && poll?.lockMode && <div className="mb-4"><Message error>ExamPlan is locked at the moment. You can look at everything, but nothing can be changed.</Message></div>}
        <Routes>
          <Route path="/login" element={user ? <Navigate to={home} replace /> : <Login />} />
          <Route path="/student" element={only('student', <Student />)} />
          <Route path="/teacher" element={only('teacher', <Teacher />)} />
          <Route path="/admin/*" element={only('admin', <Admin />)} />
          <Route path="*" element={<Navigate to={home} replace />} />
        </Routes>
      </main>
    </Session.Provider>
  )
}

function Header({ user, onLogout }) {
  const [open, setOpen] = useState(false)
  return (
    <header className="border-b border-stone-200 bg-white">
      <div className="mx-auto flex max-w-6xl items-center gap-3 px-4 py-3 sm:px-6">
        <img src="/icon.svg" alt="" className="size-7" />
        <span className="font-semibold">ExamPlan</span>
        <span className="ml-auto truncate text-sm text-stone-600">{user.name}</span>
        <Button className="whitespace-nowrap" onClick={() => setOpen(true)}>Password</Button>
        <Button className="whitespace-nowrap" onClick={() => post('/logout').catch(() => {}).finally(onLogout)}>Log out</Button>
      </div>
      {open && <PasswordDialog onClose={() => setOpen(false)} />}
    </header>
  )
}

function PasswordDialog({ onClose }) {
  const [current, setCurrent] = useState('')
  const [next, setNext] = useState('')
  const { run, busy, message } = useAction()
  const save = async (event) => {
    event.preventDefault()
    if (await run(() => post('/password', { current, next }), 'Your password was changed. Other devices were logged out.')) {
      setCurrent('')
      setNext('')
    }
  }
  return (
    <Dialog title="Change password" onClose={onClose}>
      <form className="space-y-4" onSubmit={save}>
        <Field label="Current password" type="password" autoComplete="current-password" required value={current} onChange={(e) => setCurrent(e.target.value)} />
        <Field label="New password" hint="8 to 72 characters, with a letter and a digit" type="password" autoComplete="new-password" required value={next} onChange={(e) => setNext(e.target.value)} />
        {message}
        <Button type="submit" look="primary" disabled={busy}>Change password</Button>
      </form>
    </Dialog>
  )
}
