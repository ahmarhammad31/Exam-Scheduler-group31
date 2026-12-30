import { Card, Empty, ExamList, Loading } from '../parts.jsx'
import { useLive } from '../session.jsx'
import { count } from '../time.js'
import CourseSearch from './CourseSearch.jsx'

export default function Student() {
  const { data, error } = useLive('/student')
  if (!data) return <Loading error={error} />
  const changed = data.exams.filter((exam) => exam.changed).length
  return (
    <div className="space-y-6">
      <div>
        <h1 className="text-2xl font-semibold">{data.name}</h1>
        <p className="text-stone-500">
          {data.rollNo} · {data.programme}
        </p>
      </div>
      <Card
        title="My exams"
        note={data.version === 0 ? '' : `Version ${data.version}${changed ? ` · ${count(changed, 'exam')} changed since the last version` : ''}`}
      >
        {data.version === 0 ? (
          <Empty>The timetable has not been published yet. It will appear here on its own.</Empty>
        ) : data.exams.length ? (
          <ExamList exams={data.exams} />
        ) : (
          <Empty>You are not enrolled in any course.</Empty>
        )}
      </Card>
      <CourseSearch />
    </div>
  )
}
