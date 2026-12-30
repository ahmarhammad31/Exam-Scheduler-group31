import { useEffect, useState } from 'react'
import { post } from '../../api.js'
import { Button, Card, Dialog, Grid, Loading, Message, Select, useAction } from '../../parts.jsx'
import { useLive, useSession } from '../../session.jsx'
import { count, timeName } from '../../time.js'
import { SlotFields } from '../Teacher.jsx'

export default function Timetable() {
  const { data, error, reload } = useLive('/admin/timetable')
  const menu = useLive('/admin/menu')
  const [filter, setFilter] = useState('')
  const [open, setOpen] = useState(null)
  if (!data) return <Loading error={error} />

  const [department, programme] = filter.split('|')
  const shown = data.filter((exam) => (!department || exam.department === department) && (!programme || exam.programme === programme))
  const unplaced = shown.filter((exam) => !exam.time)
  const placed = shown.length - unplaced.length

  // The menu comes in pre-order, so a programme belongs to the last department before it.
  let last = ''
  const options = (menu.data ?? []).map((item) => {
    if (item.depth === 1) last = item.name
    return { ...item, value: item.depth === 1 ? item.name : `${last}|${item.name}` }
  })

  const button = (exam) => (
    <button
      key={exam.id}
      type="button"
      title={`${exam.name}, ${count(exam.students, 'student')}`}
      onClick={() => setOpen(exam)}
      className={`rounded-md border px-1.5 py-0.5 text-xs font-medium hover:border-teal-600 ${exam.changed ? 'border-amber-300 bg-amber-100' : 'border-stone-200 bg-stone-50'}`}
    >
      {exam.code}
    </button>
  )
  return (
    <div className="space-y-6">
      <Card
        title="Draft timetable"
        note={`${count(placed, 'exam')} shown. Choose an exam to see its rooms or to move it. Yellow means different from the published version.`}
        action={
          <div className="w-56">
            <Select label="Department or programme" value={filter} onChange={(e) => setFilter(e.target.value)}>
              <option value="">All</option>
              {options.map((item) => (
                <option key={item.value} value={item.value}>
                  {item.depth === 2 ? '\u00a0\u00a0\u00a0' : ''}
                  {item.name} ({item.courses})
                </option>
              ))}
            </Select>
          </div>
        }
      >
        <Grid
          cell={(day, slot) => (
            <div className="flex flex-wrap gap-1">{shown.filter((exam) => exam.time?.day === day && exam.time.slot === slot).map(button)}</div>
          )}
        />
      </Card>
      {unplaced.length > 0 && (
        <Card title="Not scheduled">
          <div className="flex flex-wrap gap-1">{unplaced.map(button)}</div>
        </Card>
      )}
      {open && <ExamDialog exam={data.find((one) => one.id === open.id) ?? open} onClose={() => setOpen(null)} onMoved={reload} />}
    </div>
  )
}

function ExamDialog({ exam, onClose, onMoved }) {
  const { period } = useSession()
  const [day, setDay] = useState(exam.time?.day ?? 0)
  const [slot, setSlot] = useState(exam.time?.slot ?? 0)
  const { run, busy, message } = useAction()
  const same = exam.time?.day === Number(day) && exam.time?.slot === Number(slot)
  const target = { courseId: exam.id, day: Number(day), slot: Number(slot) }

  const move = async () => {
    if (await run(() => post('/admin/move', target), 'The exam was moved. Publish to show it to everybody.')) onMoved()
  }
  return (
    <Dialog title={`${exam.code} ${exam.name}`} onClose={onClose}>
      <dl className="mb-5 grid grid-cols-[7rem_1fr] gap-y-1.5 text-sm">
        <dt className="text-stone-500">Time</dt>
        <dd>{timeName(period, exam.time)}</dd>
        <dt className="text-stone-500">Teacher</dt>
        <dd>{exam.teacher}</dd>
        <dt className="text-stone-500">Students</dt>
        <dd>{exam.students}</dd>
        {exam.rooms.map((room) => (
          <div key={room.name} className="contents">
            <dt className="text-stone-500">{room.name}</dt>
            <dd>
              {room.building}, {count(room.students, 'student')}. {room.invigilators.join(', ')}
            </dd>
          </div>
        ))}
      </dl>
      <h3 className="mb-2 text-sm font-semibold">Move to another slot</h3>
      <SlotFields day={day} slot={slot} setDay={setDay} setSlot={setSlot} />
      <div className="mt-4 space-y-3">
        {!same && <Preview target={target} />}
        {message}
        <Button look="primary" disabled={busy || same} onClick={move}>
          Move exam
        </Button>
      </div>
    </Dialog>
  )
}

// Asks the server what the move would do, without changing anything.
function Preview({ target }) {
  const [plan, setPlan] = useState(null)
  const [error, setError] = useState('')
  const { courseId, day, slot } = target
  useEffect(() => {
    let current = true
    setPlan(null)
    setError('')
    post('/admin/preview', { courseId, day, slot }).then(
      (result) => current && setPlan(result),
      (problem) => current && setError(problem.message),
    )
    return () => {
      current = false
    }
  }, [courseId, day, slot])
  if (error) return <Message error>{error}</Message>
  return plan ? <Plan plan={plan} /> : <p className="text-sm text-stone-500">Checking…</p>
}

export function Plan({ plan }) {
  const { period } = useSession()
  if (plan.problem) return <Message error>{plan.problem}</Message>
  const others = plan.moves.filter((move) => !move.onlyRooms)
  const rooms = plan.moves.filter((move) => move.onlyRooms)
  return (
    <div className="rounded-lg bg-stone-50 px-3.5 py-2.5 text-sm">
      <p>This is possible. {count(plan.connected, 'exam')} with shared students {plan.connected === 1 ? 'was' : 'were'} checked.</p>
      {others.length > 1 && (
        <ul className="mt-1 list-disc pl-5">
          {others.map((move) => (
            <li key={move.code}>
              {move.code} moves to {timeName(period, move.to)}
            </li>
          ))}
        </ul>
      )}
      {rooms.length > 0 && <p className="mt-1">New rooms or invigilators for {rooms.map((move) => move.code).join(', ')}.</p>}
    </div>
  )
}

