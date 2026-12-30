// All requests to the C++ server go through these two functions. The session cookie is sent by the
// browser itself, so no token is ever visible to our scripts.

async function send(path, options) {
  let response
  try {
    response = await fetch('/api' + path, options)
  } catch {
    throw new Error('The server cannot be reached. Is it running?')
  }
  const data = await response.json().catch(() => null)
  if (!response.ok) {
    const error = new Error(data?.error ?? 'Something went wrong. Please try again.')
    error.status = response.status
    throw error
  }
  return data
}

export const get = (path) => send(path)

// `body` is an object, or a Blob for the CSV files.
export const post = (path, body = {}) =>
  send(path, {
    method: 'POST',
    headers: { 'X-ExamPlan': '1' },
    body: body instanceof Blob ? body : JSON.stringify(body),
  })
