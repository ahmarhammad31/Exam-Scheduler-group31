// Load test: many browsers ask for a page at the same time, while the server is running.
//
//   node tools/load_test.mjs <username> <password> [browsers] [seconds] [port]
//
// Every browser polls and loads the user's own page again and again without a pause, which is much
// more than a real browser does (one small request every 5 seconds). The browsers are spread over
// several threads, so that this program is not the slow part.
import http from 'node:http'
import { Worker, isMainThread, parentPort, workerData } from 'node:worker_threads'

const THREADS = 4

function send(port, method, path, headers, body = '') {
  return new Promise((resolve) => {
    const request = http.request({ host: '127.0.0.1', port, method, path, headers, agent: false }, (response) => {
      let text = ''
      response.on('data', (part) => (text += part))
      response.on('end', () => resolve({ status: response.statusCode, headers: response.headers, text }))
    })
    request.on('error', (error) => resolve({ status: error.code }))
    request.end(body)
  })
}

async function main() {
  const [username, password, browsers = '50', seconds = '10', port = '8080'] = process.argv.slice(2)
  if (!password) return console.error('Use: node tools/load_test.mjs <username> <password> [browsers] [seconds] [port]')
  const body = JSON.stringify({ username, password })
  const login = await send(port, 'POST', '/api/login', { 'X-ExamPlan': '1', 'Content-Length': Buffer.byteLength(body) }, body)
  if (login.status !== 200) return console.error(login.text ?? 'The server cannot be reached.')
  const { role } = JSON.parse(login.text)
  const cookie = login.headers['set-cookie'][0].split(';')[0]
  const pages = ['/api/poll', role === 'admin' ? '/api/admin/overview' : '/api/' + role]

  const results = await Promise.all(
    Array.from({ length: THREADS }, (_, i) => {
      const count = Math.floor((Number(browsers) + i) / THREADS)
      const data = { count, seconds: Number(seconds), port, pages, cookie }
      return new Promise((resolve) => new Worker(new URL(import.meta.url), { workerData: data }).on('message', resolve))
    }),
  )
  const times = results.flatMap((one) => one.times).sort((a, b) => a - b)
  const failed = {}
  for (const one of results) for (const [why, count] of Object.entries(one.failed)) failed[why] = (failed[why] ?? 0) + count
  const at = (part) => times[Math.floor((times.length - 1) * part)].toFixed(1)
  console.log(`${browsers} browsers, ${seconds} seconds, ${pages.join(' and ')}`)
  console.log(`${times.length} requests, ${JSON.stringify(failed)} failed, ${Math.round(times.length / Number(seconds))} per second`)
  console.log(`half answered within ${at(0.5)} ms, 95% within ${at(0.95)} ms, slowest ${at(1)} ms`)
}

async function thread({ count, seconds, port, pages, cookie }) {
  const times = []
  const failed = {} // status or network error -> how often
  const end = performance.now() + seconds * 1000
  const browser = async (number) => {
    for (let i = number; performance.now() < end; i++) {
      const start = performance.now()
      const answer = await send(port, 'GET', pages[i % pages.length], { cookie })
      if (answer.status !== 200) failed[answer.status] = (failed[answer.status] ?? 0) + 1
      times.push(performance.now() - start)
    }
  }
  await Promise.all(Array.from({ length: count }, (_, i) => browser(i)))
  parentPort.postMessage({ times, failed })
}

if (isMainThread) await main()
else await thread(workerData)
