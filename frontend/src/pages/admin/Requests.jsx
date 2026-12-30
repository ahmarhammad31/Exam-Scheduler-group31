import { useState } from 'react'
import { post } from '../../api.js'
import { Badge, Button, Card, Dialog, Empty, Field, Loading, useAction } from '../../parts.jsx'
import { useLive, useSession } from '../../session.jsx'
import { dateTime, timeName } from '../../time.js'
import { STATUS_COLOR } from '../Teacher.jsx'
import { Plan } from './Timetable.jsx'

export default function Requests() {
  const { period } = useSession()
  const { data, error, reload } = useLive('/admin/requests')
  const [rejecting, setRejecting] = useState(null)
  const { run, busy, message } = useAction()
  if (!data) return <Loading error={error} />

  const approve = async (request) => {
    const text = (result) => (result.approved ? `${request.code} was moved. Publish to show it to everybody.` : `${request.code} could not move, so the request was rejected: ${result.answer}`)
    if (await run(() => post('/admin/approve', { id: request.id }), text)) reload()
  }
  return (
    <div className="space-y-6">
      <Card title="Waiting" note="The earliest exam comes first.">
        {message}
        {data.waiting.length === 0 && <Empty>No requests are waiting.</Empty>}
        <ul className="divide-y divide-stone-100">
          {data.waiting.map((request) => (
            <li key={request.id} className="space-y-3 py-4">
              <div className="flex flex-wrap items-start justify-between gap-3">
                <div className="text-sm">
                  <p className="text-base font-medium">
                    {request.code} <span className="font-normal text-stone-600">{request.course}</span>
                  </p>
                  <p>
                    {timeName(period, request.now)} → <span className="font-medium">{timeName(period, request.to)}</span>
                  </p>
                  <p className="text-stone-500">
                    {request.teacher}, {dateTime(request.createdAt)}: “{request.reason}”
                  </p>
                </div>
                <div className="flex gap-2">
                  <Button look="danger" disabled={busy} onClick={() => setRejecting(request)}>Reject</Button>
                  <Button look="primary" disabled={busy || !!request.plan.problem} onClick={() => approve(request)}>Approve</Button>
                </div>
              </div>
              <Plan plan={request.plan} />
            </li>
          ))}
        </ul>
      </Card>
      <Card title="Decided">
        {data.decided.length === 0 && <Empty>No request has been decided yet.</Empty>}
        <ul className="divide-y divide-stone-100 text-sm">
          {data.decided.map((request) => (
            <li key={request.id} className="flex flex-wrap items-start justify-between gap-3 py-2.5">
              <div>
                <p>
                  <span className="font-medium">{request.code}</span> to {timeName(period, request.to)}, {request.teacher}
                </p>
                <p className="text-stone-500">{request.answer}</p>
              </div>
              <Badge color={STATUS_COLOR[request.status]}>{request.status}</Badge>
            </li>
          ))}
        </ul>
      </Card>
      {rejecting && <RejectDialog request={rejecting} onClose={() => setRejecting(null)} onDone={reload} />}
    </div>
  )
}

function RejectDialog({ request, onClose, onDone }) {
  const [reason, setReason] = useState(request.plan.problem)
  const { run, busy, message } = useAction()
  const send = async (event) => {
    event.preventDefault()
    if (await run(() => post('/admin/reject', { id: request.id, reason: reason.trim() }))) {
      onDone()
      onClose()
    }
  }
  return (
    <Dialog title={`Reject the request for ${request.code}`} onClose={onClose}>
      <form className="space-y-4" onSubmit={send}>
        <Field label="Reason" hint={`${request.teacher} will see this.`} maxLength={127} required value={reason} onChange={(e) => setReason(e.target.value)} />
        {message}
        <Button type="submit" look="danger" disabled={busy}>Reject request</Button>
      </form>
    </Dialog>
  )
}
