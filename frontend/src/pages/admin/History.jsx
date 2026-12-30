import { useState } from 'react'
import { post } from '../../api.js'
import { Button, Card, Empty, Grid, Loading, useAction } from '../../parts.jsx'
import { useLive } from '../../session.jsx'
import { count, dateTime } from '../../time.js'

const TEXT = {
  import: () => 'New data was imported',
  generate: (one) => `Generated the timetable (${count(one.exams, 'exam')} changed)`,
  move: (one) => `Moved ${one.code ?? 'an exam'}${one.exams > 1 ? ` and changed ${count(one.exams - 1, 'other exam')}` : ''}`,
  undo: (one) => `Undid a change (${count(one.exams, 'exam')})`,
  publish: () => 'Published a version',
  restore: (one) => `Went back to an older timetable (${count(one.exams, 'exam')} changed)`,
  settings: () => 'Changed the settings',
  archive: () => 'Archived the semester',
}

export default function History() {
  const [number, setNumber] = useState(0) // 0 is always the newest version
  const version = useLive('/admin/version?number=' + number)
  const history = useLive('/admin/history')
  const { run, busy, message } = useAction()
  if (!history.data) return <Loading error={history.error} />

  const act = async (path, body, success) => {
    if (await run(() => post('/admin/' + path, body), success)) history.reload()
  }
  const shown = version.data
  return (
    <div className="space-y-6">
      {message}
      <Card
        title={shown ? `Version ${shown.number}` : 'Published versions'}
        note={shown ? `Published ${dateTime(shown.when)}. Yellow means changed since the version before.` : ''}
        action={
          shown && (
            <div className="flex flex-wrap gap-2">
              <Button disabled={shown.older === null} onClick={() => setNumber(shown.older)}>← Older</Button>
              <Button disabled={shown.newer === null} onClick={() => setNumber(shown.newer)}>Newer →</Button>
              <Button disabled={busy} onClick={() => act('restore-version', { number: shown.number }, `Your draft is now the same as version ${shown.number}. Publish to show it to everybody.`)}>
                Use as draft
              </Button>
            </div>
          )
        }
      >
        {shown ? (
          <Grid
            cell={(day, slot) => (
              <div className="flex flex-wrap gap-1">
                {shown.exams
                  .filter((exam) => exam.time?.day === day && exam.time.slot === slot)
                  .map((exam) => (
                    <span key={exam.id} title={exam.name} className={`rounded-md border px-1.5 py-0.5 text-xs font-medium ${exam.changed ? 'border-amber-300 bg-amber-100' : 'border-stone-200 bg-stone-50'}`}>
                      {exam.code}
                    </span>
                  ))}
              </div>
            )}
          />
        ) : version.error ? (
          <Loading error={version.error} />
        ) : (
          <Empty>Nothing has been published yet.</Empty>
        )}
      </Card>
      <Card
        title="All changes"
        note="The newest 100. The log is never rewritten: an undo is a new line too."
        action={
          <Button disabled={busy || history.data.undoSteps === 0} onClick={() => act('undo', {}, 'The last change was taken back.')}>
            Undo last change ({history.data.undoSteps})
          </Button>
        }
      >
        {history.data.actions.length === 0 && <Empty>Nothing has happened yet.</Empty>}
        <ol className="divide-y divide-stone-100 text-sm">
          {history.data.actions.map((one) => (
            <li key={one.number} className="flex flex-wrap gap-x-4 py-2">
              <span className="w-32 text-stone-500">{dateTime(one.when)}</span>
              <span className="flex-1">{TEXT[one.kind](one)}</span>
              <span className="text-stone-500">{one.user ?? 'server'}</span>
            </li>
          ))}
        </ol>
      </Card>
    </div>
  )
}
