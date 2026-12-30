import { createContext, useCallback, useContext, useEffect, useRef, useState } from 'react'
import { get } from './api.js'

// { user, period, poll, setUser, reloadPeriod }
export const Session = createContext(null)
export const useSession = () => useContext(Session)

// Asks the server for its version numbers every few seconds.
export function usePoll(user, onLoggedOut) {
  const [poll, setPoll] = useState(null)
  const loggedOut = useRef(onLoggedOut)
  loggedOut.current = onLoggedOut

  useEffect(() => {
    if (!user) return setPoll(null)
    let timer
    let stopped = false
    const ask = async () => {
      let seconds = 5
      try {
        const next = await get('/poll')
        if (stopped) return
        seconds = next.poll
        // Keep the old object if nothing changed, so no page draws itself again.
        setPoll((old) => (JSON.stringify({ ...next, offline: false }) === JSON.stringify(old) ? old : { ...next, offline: false }))
      } catch (error) {
        if (stopped) return
        if (error.status === 401) return loggedOut.current()
        setPoll((old) => (old && !old.offline ? { ...old, offline: true } : old))
      }
      timer = setTimeout(ask, seconds * 1000)
    }
    ask()
    return () => {
      stopped = true
      clearTimeout(timer)
    }
  }, [user])
  return poll
}

// Loads data from the server, and loads it again when the poll shows that something changed.
export function useLive(path) {
  const { user, poll } = useSession()
  const change = user.role === 'student' ? poll?.version : poll?.revision
  const [state, setState] = useState({ path: null, data: null, error: '' })
  const latest = useRef(0)

  const reload = useCallback(async () => {
    const number = ++latest.current
    try {
      const data = await get(path)
      if (number === latest.current) setState({ path, data, error: '' })
    } catch (error) {
      if (number === latest.current) setState((old) => ({ path, data: old.path === path ? old.data : null, error: error.message }))
    }
  }, [path])

  useEffect(() => {
    reload()
  }, [reload, change])
  return { data: state.path === path ? state.data : null, error: state.error, reload }
}
