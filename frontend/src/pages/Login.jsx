import { useState } from 'react'
import { post } from '../api.js'
import { Button, Field, useAction } from '../parts.jsx'
import { useSession } from '../session.jsx'

export default function Login() {
  const { period, setUser } = useSession()
  const [signUp, setSignUp] = useState(false)
  const [name, setName] = useState('')
  const [password, setPassword] = useState('')
  const { run, busy, message } = useAction()

  const send = async (event) => {
    event.preventDefault()
    const user = await run(async () => {
      if (signUp) await post('/signup', { rollNo: name, password })
      return post('/login', { username: name, password })
    })
    if (user) setUser(user)
  }

  return (
    <div className="mx-auto mt-10 max-w-sm sm:mt-20">
      <div className="mb-6 flex items-center gap-3">
        <img src="/icon.svg" alt="" className="size-10" />
        <div>
          <h1 className="text-xl font-semibold">ExamPlan</h1>
          <p className="text-sm text-stone-500">Exam timetable and invigilation</p>
        </div>
      </div>
      <form onSubmit={send} className="space-y-4 rounded-xl border border-stone-200 bg-white p-6">
        <h2 className="font-semibold">{signUp ? 'Create a student account' : 'Log in'}</h2>
        <Field
          label={signUp ? 'Roll number' : 'Username'}
          hint={signUp ? '' : 'Students: your roll number. Teachers: your name, such as dr.ali.khan'}
          autoComplete="username"
          autoCapitalize="none"
          required
          value={name}
          onChange={(e) => setName(e.target.value)}
        />
        <Field
          label="Password"
          hint={signUp ? '8 to 72 characters, with a letter and a digit' : ''}
          type="password"
          autoComplete={signUp ? 'new-password' : 'current-password'}
          required
          value={password}
          onChange={(e) => setPassword(e.target.value)}
        />
        {message}
        <Button type="submit" look="primary" className="w-full" disabled={busy}>
          {busy ? 'Please wait…' : signUp ? 'Create account' : 'Log in'}
        </Button>
      </form>
      {(period.registrationOpen || signUp) && (
        <p className="mt-4 text-center text-sm text-stone-600">
          {signUp ? 'Already have an account?' : 'New student?'}{' '}
          <button type="button" className="font-medium text-teal-700 hover:underline" onClick={() => setSignUp(!signUp)}>
            {signUp ? 'Log in' : 'Create an account'}
          </button>
        </p>
      )}
    </div>
  )
}
