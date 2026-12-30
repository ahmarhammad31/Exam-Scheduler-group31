import { useState } from 'react'
import { post } from '../api.js'
import { Badge, Button, Card, Dialog, Empty, ExamList, Field, Loading, Select, useAction } from '../parts.jsx'
import { useLive, useSession } from '../session.jsx'
import { count, dateTime, dayName, slotName, timeName } from '../time.js'
import CourseSearch from './CourseSearch.jsx'

export const STATUS_COLOR = { waiting: 'amber', approved: 'green', rejected: 'red', undone: 'gray' }

export default function Teacher() {
  const { period } = useSession()
  const { data, error, reload } = useLive('/teacher')
  const [exam, setExam] = useState(null)
  if (!data) return <Loading error={error} />
  return (
    <div className="space-y-6">
      <div>
        <h1 className="text-2xl font-semibold">{data.name}</h1>
        <p className="text-stone-500">
          {count(data.exams.length, 'exam')} · {data.duties.length} invigilation {data.duties.length === 1 ? 'duty' : 'duties'}
        </p>
      </div>
      <Card title="My exams" note={data.version ? `Version ${data.version}` : ''}>
        {data.exams.length === 0 ? (
          <Empty>You have no courses this semester.</Empty>
        ) : (
          <ExamList exams={data.exams} showStudents aside={(one) => one.time && <Button onClick={() => setExam(one)}>Ask to move</Button>} />
        )}
      </Card>
      <Card title="My invigilation duties" note="Only the room where you have to be">
        {data.duties.length ? <ExamList exams={data.duties} /> : <Empty>{data.version ? 'You have no duties.' : 'The timetable has not been published yet.'}</Empty>}
      </Card>
      <Card title="My requests" note={`You can send ${data.limit} requests in ${data.windowHours} hours.`}>
        {data.requests.length === 0 && <Empty>You have not sent any requests.</Empty>}
        <ul className="divide-y divide-stone-100">
          {data.requests.map((request) => (
            <li key={request.id} className="flex flex-wrap items-start justify-between gap-3 py-3 text-sm">
              <div>
                <p className="font-medium">
                  {request.code} to {timeName(period, request.to)}
                </p>
                <p className="text-stone-500">
                  {dateTime(request.createdAt)} · {request.reason}
                </p>
                {request.answer && <p className="mt-1">{request.answer}</p>}
              </div>
              <Badge color={STATUS_COLOR[request.status]}>{request.status}</Badge>
            </li>
          ))}
        </ul>
      </Card>
      <CourseSearch />
      {exam && <RequestDialog exam={exam} onClose={() => setExam(null)} onSent={reload} />}
    </div>
  )
}

function RequestDialog({ exam, onClose, onSent }) {
  const { period } = useSession()
  const [day, setDay] = useState(exam.time.day)
  const [slot, setSlot] = useState(exam.time.slot)
  const [reason, setReason] = useState('')
  const [sent, setSent] = useState(false)
  const { run, busy, message } = useAction()
  const send = async (event) => {
    event.preventDefault()
    const body = { courseId: exam.id, day: Number(day), slot: Number(slot), reason: reason.trim() }
    if (await run(() => post('/teacher/requests', body), 'Your request was sent. The decision will appear under “My requests”.')) {
      setSent(true)
      onSent()
    }
  }
  return (
    <Dialog title={`Move ${exam.code}`} onClose={onClose}>
      <form className="space-y-4" onSubmit={send}>
        <p className="text-sm text-stone-600">Now: {timeName(period, exam.time)}</p>
        <SlotFields day={day} slot={slot} setDay={setDay} setSlot={setSlot} />
        <Field label="Reason" maxLength={63} required value={reason} onChange={(e) => setReason(e.target.value)} />
        {message}
        <Button type="submit" look="primary" disabled={busy || sent}>Send request</Button>
      </form>
    </Dialog>
  )
}

export function SlotFields({ day, slot, setDay, setSlot }) {
  const { period } = useSession()
  return (
    <div className="grid grid-cols-2 gap-4">
      <Select label="Day" value={day} onChange={(e) => setDay(e.target.value)}>
        {Array.from({ length: period.days }, (_, i) => (
          <option key={i} value={i}>{dayName(period, i)}</option>
        ))}
      </Select>
      <Select label="Slot" value={slot} onChange={(e) => setSlot(e.target.value)}>
        {Array.from({ length: period.slots }, (_, i) => (
          <option key={i} value={i}>{slotName(period, i, Number(day))}</option>
        ))}
      </Select>
    </div>
  )
}
