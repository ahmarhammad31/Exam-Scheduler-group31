# ExamPlan

Exam timetable and invigilation scheduler. DSA final project, Group 31.

- Ahmar Hammad (BSCS25097)
- Aaiz Ahmad (BSCS25083)

An admin imports courses, rooms, teachers, students and enrolments. The C++ server builds a conflict
graph, colours it so that no student has two exams at the same time, and gives every exam rooms and
invigilators. Teachers ask to move their exams, and students see their own timetable live.

With our sample data (150 courses, 3,000 students, 15,000 enrolments) all 150 exams fit into 25 of 36
slots without a clash, and every teacher has 5 or 6 duties.

## Start

You need g++ (MinGW-w64) and Node.js. Run these from the project folder in PowerShell.

1. Build the server: `powershell -ExecutionPolicy Bypass -File build.ps1`
2. Build the website: `cd frontend`, `npm install`, `npm run build`, `cd ..`
3. Create the first admin: `./examplan.exe create-admin admin`
4. Start: `./examplan.exe`, then open http://localhost:8080

On the first visit, log in as the admin and import the five CSV files on the **Data** page. Then press
**Generate** and **Publish** on the **Overview** page.

Sample data: `g++ -std=c++17 -O2 -static tools/generate_data.cpp -o generate_data.exe`, then
`./generate_data.exe`. It writes the five files into `sample_data`.

Students create their account with their roll number. The admin creates teacher accounts on the
**Accounts** page. `./examplan.exe --lan` lets other computers in the same network connect.

## Folders

| Folder | Content |
|---|---|
| `backend/ds` | our own data structures |
| `backend/algo` | our own algorithms |
| `backend/models` | records as they are stored in the files |
| `backend/storage` | binary files and the compressed archive |
| `backend/services` | import, timetable, requests, history, accounts, settings |
| `backend/server` | web server on sockets, JSON, routes, worker thread |
| `backend/tests` | tests, each file starts with its build command |
| `backend/third_party` | Monocypher, only for password hashing (Argon2id) |
| `frontend` | React website (Vite, Tailwind CSS) |
| `tools` | sample data and load test |

## Data structures

| Structure | Used for |
|---|---|
| Dynamic array | all records in memory |
| Graph (adjacency list) | conflict graph, the weight is the number of shared students |
| Hash table | accounts, sessions, course code to graph vertex |
| AVL tree | smallest free room that fits an exam |
| Binary search tree | search by course code and roll number |
| General tree | department, programme and course menu |
| Min-heap | teacher with the fewest duties, earliest exam in the request queue, Huffman tree |
| Singly linked list | exams of one student in date order, for the daily limit |
| Doubly linked list | published versions, older and newer |
| Stack | undo |
| Circular queue | changes that wait for the worker thread |
| Bloom filter | unknown course codes and repeated requests |
| 2D grid (day by slot) | exams, rooms and duties of each slot |

## Algorithms

| Algorithm | Used for | Time |
|---|---|---|
| Greedy graph colouring | a slot for every exam, most conflicts first | O(V · slots · degree) |
| Recursive repair (DFS) | moves a blocking exam away | limited to 100 tries |
| Breadth-first search | exams that a move can affect | O(V + E) |
| Best fit | rooms, largest exam first | O(k log r) |
| Merge sort | exams by conflicts, size and date | O(n log n) |
| Tree traversal | menu (pre-order), departments (level order) | O(n) |
| Huffman coding | archived semesters | O(n + k log k) |

## How changes work

Every change of the timetable is a job in a circular queue, and one worker thread does them in order.
So two admins can never change the timetable at the same moment. Each change is first written to
`history.log`, which is only ever added to. At start-up the log is played again, and that gives back the
timetable, the undo steps and the published versions.

The timetable is a draft until the admin publishes it. Browsers ask for the version number every 5
seconds and load their page again only if it has changed.

## Load test

`node tools/load_test.mjs <username> <password> 50 10` sends requests from 50 browsers for 10 seconds.
