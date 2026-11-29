# Clinic Appointment & Queue Management System

A console application in C for a small clinic. It handles appointment scheduling, a walk-in queue with emergency priority, doctor assignment, wait-time estimates and daily reports.

## Features

- Doctor profiles (name, specialization, average consultation time, slot table) and patient records (ID, name, symptoms), stored in structures
- Book and cancel appointments in 15-minute slots (09:00 to 13:00)
- Walk-in queue built as a linked list; emergency patients are placed ahead of normal patients
- Wait-time estimate shown when a walk-in is added
- Serve-next logic: emergency first, then a due appointment, then the normal walk-in queue
- Reports: appointments per doctor, average waiting time, missed appointments
- Input validation on every numeric and time entry

## Requirements

- A C compiler such as `gcc` (any C99 compiler works)
- No external libraries

## Build and run

```bash
gcc -Wall -Wextra -o clinic clinic.c
./clinic
```

On Windows with MinGW: `gcc -o clinic.exe clinic.c` then `clinic.exe`.

## Menu

| Option | Action |
|---|---|
| 1 | Register a patient (returns a patient ID, starting at 1001) |
| 2 | Book an appointment (patient ID, doctor, slot) |
| 3 | Cancel an appointment |
| 4 | Add a walk-in (new or existing patient, emergency flag) |
| 5 | Serve the next patient for a chosen doctor |
| 6 | Show the walk-in queue |
| 7 | Reports |
| 8 | Set the clock (hh:mm, cannot go backwards) |
| 9 | List doctors |
| 0 | Exit |

Three doctors are preloaded:

| ID | Name | Specialization | Avg consultation |
|---|---|---|---|
| 1 | Sharma | General | 10 min |
| 2 | Verma | Pediatrics | 15 min |
| 3 | Khan | Orthopedics | 20 min |

## How it works

**Time.** Time is stored as minutes since midnight (540 = 09:00). The clock is simulated, so use option 8 to move it forward. An appointment is marked *Missed* if it is still unserved more than 15 minutes after its slot time.

**Serving order.** For the chosen doctor:
1. An emergency at the head of the queue
2. The earliest booked appointment whose slot time has arrived
3. The head of the normal walk-in queue

Consultation starts at the later of the current clock and the time the doctor becomes free. Waiting time is start time minus ready time (slot time for appointments, arrival time for walk-ins).

**Wait estimate.**

```
wait = time until earliest doctor is free
       + (patients ahead x average consultation time) / number of doctors
```

This is an estimate, not a guarantee.

**Queue.** `enqueue()` uses a pointer to a pointer (`Node **pp`). For an emergency it skips existing emergency nodes and links in there; for a normal patient it walks to the tail. No special case is needed for an empty list.

**Memory.** Patients and appointments live in arrays that double with `realloc()` when full. Queue nodes use `malloc()` and are released with `free()` when served and on exit.

## Sample session

```
Serving John (EMERGENCY walk-in) with Sharma  09:00-09:10, waited 0 min
Serving Asha (appointment) with Sharma  09:10-09:20, waited 10 min
Serving Meena (walk-in) with Sharma  09:20-09:30, waited 20 min

Average waiting time: 10.0 min over 3 patients
```

## Files

| File | Description |
|---|---|
| `clinic.c` | Complete source code |
| `clinic_code.md` | Source code in Markdown |
| `Clinic_Project_Report.docx` | Project report with algorithms, flowcharts and test cases |
| `README.md` | This file |

## Course outcomes covered

| CO | Where |
|---|---|
| CO1 | Algorithms and flowcharts for booking, serving and enqueue (see the report) |
| CO2 | Input validation, branching on priority and status, time calculations |
| CO3 | Arrays and loops for slot tables, scheduling and reports |
| CO4 | Pointer-based linked-list queue, `malloc`/`free`, `realloc` |
| CO5 | Modular, menu-driven application |

## Limitations

- Data is kept in memory only and is lost on exit
- The clock is simulated rather than read from the system
- Slots are 15 minutes for every doctor
- Walk-ins go to whichever doctor is served next, not by specialization
