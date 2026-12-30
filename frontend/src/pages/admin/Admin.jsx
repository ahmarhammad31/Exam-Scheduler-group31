import { NavLink, Navigate, Route, Routes } from 'react-router-dom'
import { Loading } from '../../parts.jsx'
import { useLive } from '../../session.jsx'
import Accounts from './Accounts.jsx'
import Data from './Data.jsx'
import History from './History.jsx'
import Overview from './Overview.jsx'
import Requests from './Requests.jsx'
import Settings from './Settings.jsx'
import Timetable from './Timetable.jsx'

const PAGES = [
  ['overview', 'Overview'],
  ['timetable', 'Timetable'],
  ['requests', 'Requests'],
  ['history', 'History'],
  ['data', 'Data'],
  ['accounts', 'Accounts'],
  ['settings', 'Control panel'],
]

export default function Admin() {
  const overview = useLive('/admin/overview')
  if (!overview.data) return <Loading error={overview.error} />
  return (
    <>
      <nav className="mb-6 flex gap-1 overflow-x-auto border-b border-stone-200" aria-label="Admin pages">
        {PAGES.map(([path, name]) => (
          <NavLink
            key={path}
            to={'/admin/' + path}
            className={({ isActive }) =>
              `border-b-2 px-3 py-2 text-sm font-medium whitespace-nowrap ${isActive ? 'border-teal-700 text-teal-800' : 'border-transparent text-stone-600 hover:text-stone-900'}`
            }
          >
            {name}
            {path === 'requests' && overview.data.waitingRequests > 0 && (
              <span className="ml-1.5 rounded-full bg-amber-200 px-1.5 text-xs text-amber-900">{overview.data.waitingRequests}</span>
            )}
          </NavLink>
        ))}
      </nav>
      <Routes>
        <Route path="overview" element={<Overview {...overview} />} />
        <Route path="timetable" element={<Timetable />} />
        <Route path="requests" element={<Requests />} />
        <Route path="history" element={<History />} />
        <Route path="data" element={<Data overview={overview.data} />} />
        <Route path="accounts" element={<Accounts />} />
        <Route path="settings" element={<Settings />} />
        <Route path="*" element={<Navigate to="/admin/overview" replace />} />
      </Routes>
    </>
  )
}
