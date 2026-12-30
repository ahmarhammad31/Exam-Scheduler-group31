import { Link } from 'react-router-dom'
import { post } from '../../api.js'
import { Button, Card, Empty, useAction } from '../../parts.jsx'
import { useSession } from '../../session.jsx'
import { count, dateTime } from '../../time.js'

export default function Overview({ data, reload }) {
  const { period } = useSession()
  const { run, busy, message } = useAction()
  const act = async (path, success) => {
    if (await run(() => post('/admin/' + path), success)) reload()
  }
  const generate = () => {
    if (data.placed && !window.confirm('Generate a new timetable? The current draft is replaced. You can undo this.')) return
    act('generate', 'The timetable was generated.')
  }

  if (data.courses === 0)
    return (
      <Card title="Welcome to ExamPlan">
        <p className="text-sm text-stone-600">Start by importing the rooms, teachers, students, courses and enrolments.</p>
        <Link to="/admin/data" className="mt-4 inline-block rounded-lg bg-teal-700 px-3.5 py-2 text-sm font-medium text-white hover:bg-teal-800">
          Import data
        </Link>
      </Card>
    )

  const facts = [
    ['Exams scheduled', `${data.placed} of ${data.courses}`],
    ['Student clashes', data.clashes, data.clashes > 0],
    ['Slots used', `${data.slotsUsed} of ${period.days * period.slots}`],
    ['Duties per teacher', data.fewestDuties === data.mostDuties ? data.mostDuties : `${data.fewestDuties} to ${data.mostDuties}`],
  ]
  return (
    <div className="space-y-6">
      <Card
        title={data.version ? `Version ${data.version} is published` : 'Nothing is published yet'}
        note={
          data.unpublished
            ? `${count(data.unpublished, 'exam')} in your draft ${data.unpublished === 1 ? 'is' : 'are'} different. Teachers and students do not see this yet.`
            : data.version
              ? `Published ${dateTime(data.publishedAt)}. Your draft is the same.`
              : 'Generate a timetable, check it, then publish it.'
        }
        action={
          <div className="flex flex-wrap gap-2">
            <Button disabled={busy || data.undoSteps === 0} onClick={() => act('undo', 'The last change was taken back.')}>
              Undo
            </Button>
            <Button look={data.placed ? 'normal' : 'primary'} disabled={busy} onClick={generate}>
              Generate
            </Button>
            <Button look={data.placed ? 'primary' : 'normal'} disabled={busy || data.unpublished === 0} onClick={() => act('publish', 'The timetable was published.')}>
              Publish
            </Button>
          </div>
        }
      >
        {message}
        <dl className="mt-4 grid grid-cols-2 gap-x-6 gap-y-4 border-t border-stone-100 pt-4 sm:grid-cols-4">
          {facts.map(([name, value, bad]) => (
            <div key={name}>
              <dt className="text-sm text-stone-500">{name}</dt>
              <dd className={`text-2xl font-semibold ${bad ? 'text-red-700' : ''}`}>{value}</dd>
            </div>
          ))}
        </dl>
      </Card>

      {data.placed > 0 && data.unplaced.length > 0 && (
        <Card title={`${count(data.unplaced.length, 'exam')} could not be scheduled`} note="Add rooms, teachers or days, or change the rules in the control panel. Then generate again.">
          <ul className="divide-y divide-stone-100 text-sm">
            {data.unplaced.map((exam) => (
              <li key={exam.code} className="flex gap-4 py-2">
                <span className="w-24 shrink-0 font-medium">{exam.code}</span>
                <span className="text-stone-600">{exam.reason}</span>
              </li>
            ))}
          </ul>
        </Card>
      )}

      <Card
        title="Departments"
        note={`${count(data.students, 'student')}, ${count(data.enrolments, 'enrolment')}, ${count(data.teachers, 'teacher')}, ${count(data.rooms, 'room')}`}
      >
        {data.departments.length === 0 && <Empty>No departments</Empty>}
        <table className="w-full text-sm">
          <thead>
            <tr className="text-left text-stone-500">
              <th className="py-1.5 font-medium">Department</th>
              <th className="py-1.5 text-right font-medium">Courses</th>
              <th className="py-1.5 text-right font-medium">Enrolments</th>
            </tr>
          </thead>
          <tbody>
            {data.departments.map((one) => (
              <tr key={one.name} className="border-t border-stone-100">
                <td className="py-1.5 font-medium">{one.name}</td>
                <td className="py-1.5 text-right tabular-nums">{one.courses}</td>
                <td className="py-1.5 text-right tabular-nums">{one.seats.toLocaleString()}</td>
              </tr>
            ))}
          </tbody>
        </table>
      </Card>
    </div>
  )
}
