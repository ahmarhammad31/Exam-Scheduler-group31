import { useEffect, useState } from 'react'
import { get } from '../api.js'
import { Card, Empty, ExamList, Field, Message } from '../parts.jsx'

export default function CourseSearch() {
  const [text, setText] = useState('')
  const [found, setFound] = useState(null)
  const [error, setError] = useState('')

  useEffect(() => {
    if (!text.trim()) return setFound(null)
    let current = true
    // Waits until the user stops typing for a moment.
    const timer = setTimeout(() => {
      get('/courses?q=' + encodeURIComponent(text.trim())).then(
        (list) => current && (setFound(list), setError('')),
        (problem) => current && setError(problem.message),
      )
    }, 250)
    return () => {
      current = false
      clearTimeout(timer)
    }
  }, [text])

  return (
    <Card title="Find a course">
      <Field label="Course code" placeholder="CS-2" value={text} onChange={(e) => setText(e.target.value)} />
      <div className="mt-3">
        <Message error>{error}</Message>
        {found && (found.length ? <ExamList exams={found} /> : <Empty>No course code starts with “{text.trim()}”.</Empty>)}
      </div>
    </Card>
  )
}
