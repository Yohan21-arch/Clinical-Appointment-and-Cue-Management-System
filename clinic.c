/*
 * Clinic Appointment & Queue Management System
 * ---------------------------------------------------------------
 * Structures : Doctor, Patient, Appt
 * Arrays     : fixed doctor array, per-doctor slot arrays
 * Pointers   : linked-list walk-in queue (emergency nodes kept in front)
 * Dynamic mem: patient list and appointment list grow with realloc()
 * Time       : minutes since midnight (540 = 09:00); slots are 15 min
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OPEN_TIME 540          /* 09:00 */
#define SLOT_LEN  15           /* minutes per slot */
#define NSLOTS    16           /* 09:00 - 13:00 */
#define GRACE     15           /* minutes late before appointment is "missed" */
#define MAXDOC    5

/* ------------------------- data structures ------------------------- */
typedef struct {
    int  id;
    char name[40];
    char spec[30];
    int  avg;                  /* average consultation minutes */
    int  slots[NSLOTS];        /* 0 = free, else patient id */
    int  freeAt;               /* time the doctor becomes free */
    int  served;
} Doctor;

typedef struct {
    int  id;
    char name[40];
    char symptoms[80];
} Patient;

typedef enum { BOOKED, SERVED, MISSED, CANCELLED } Status;
static const char *STATUS_TXT[] = { "Booked", "Served", "Missed", "Cancelled" };

typedef struct {
    int    pid, doc, slot;
    Status st;
} Appt;

typedef struct Node {          /* walk-in queue node */
    int pid, emergency, arrival;
    struct Node *next;
} Node;

/* --------------------------- global state --------------------------- */
static Doctor  docs[MAXDOC];
static int     ndocs = 0;
static Patient *patients = NULL;  static int pcount = 0, pcap = 0;
static Appt    *appts    = NULL;  static int acount = 0, acap = 0;
static Node    *qhead = NULL;
static int     now = OPEN_TIME;
static long    totalWait = 0;     static int servedCount = 0;

/* ---------------------------- utilities ---------------------------- */
static void fmt(int t, char *buf) { sprintf(buf, "%02d:%02d", t / 60, t % 60); }
static int  slotTime(int s) { return OPEN_TIME + s * SLOT_LEN; }

static void readStr(const char *prompt, char *out, int n) {
    printf("%s", prompt);
    if (!fgets(out, n, stdin)) { out[0] = '\0'; return; }
    out[strcspn(out, "\n")] = '\0';
}

static int readInt(const char *prompt, int lo, int hi) {   /* validated input */
    char line[64], *end;
    for (;;) {
        printf("%s", prompt);
        if (!fgets(line, sizeof line, stdin)) exit(0);
        long v = strtol(line, &end, 10);
        if (end != line && (*end == '\n' || *end == '\0') && v >= lo && v <= hi)
            return (int)v;
        printf("  Invalid input. Enter a number between %d and %d.\n", lo, hi);
    }
}

static int readTime(const char *prompt) {                   /* hh:mm */
    char line[32]; int h, m;
    for (;;) {
        printf("%s", prompt);
        if (!fgets(line, sizeof line, stdin)) exit(0);
        if (sscanf(line, "%d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60)
            return h * 60 + m;
        printf("  Use hh:mm (24-hour).\n");
    }
}

static Patient *findPatient(int id) {
    for (int i = 0; i < pcount; i++) if (patients[i].id == id) return &patients[i];
    return NULL;
}
static Doctor *findDoctor(int id) {
    for (int i = 0; i < ndocs; i++) if (docs[i].id == id) return &docs[i];
    return NULL;
}
static const char *pname(int id) { Patient *p = findPatient(id); return p ? p->name : "?"; }

/* ---------------------- dynamic memory helpers --------------------- */
static int addPatient(const char *name, const char *sym) {
    if (pcount == pcap) {
        pcap = pcap ? pcap * 2 : 4;
        Patient *t = realloc(patients, pcap * sizeof(Patient));
        if (!t) { puts("Out of memory"); exit(1); }
        patients = t;
    }
    Patient *p = &patients[pcount++];
    p->id = 1000 + pcount;
    strncpy(p->name, name, sizeof p->name - 1);     p->name[sizeof p->name - 1] = '\0';
    strncpy(p->symptoms, sym, sizeof p->symptoms - 1); p->symptoms[sizeof p->symptoms - 1] = '\0';
    return p->id;
}

static Appt *newAppt(void) {
    if (acount == acap) {
        acap = acap ? acap * 2 : 8;
        Appt *t = realloc(appts, acap * sizeof(Appt));
        if (!t) { puts("Out of memory"); exit(1); }
        appts = t;
    }
    return &appts[acount++];
}

/* ------------------------- queue (pointers) ------------------------ */
static void enqueue(int pid, int emergency) {
    Node *n = malloc(sizeof(Node));
    if (!n) { puts("Out of memory"); exit(1); }
    n->pid = pid; n->emergency = emergency; n->arrival = now; n->next = NULL;

    if (emergency) {                 /* goes after the last emergency, before normals */
        Node **pp = &qhead;
        while (*pp && (*pp)->emergency) pp = &(*pp)->next;
        n->next = *pp; *pp = n;
    } else {                         /* normal: tail */
        Node **pp = &qhead;
        while (*pp) pp = &(*pp)->next;
        *pp = n;
    }
}

static Node *dequeue(void) {
    Node *n = qhead;
    if (n) qhead = n->next;
    return n;
}

static int earliestFree(void) {      /* minutes until some doctor is free */
    int best = 1 << 30;
    for (int i = 0; i < ndocs; i++) {
        int w = docs[i].freeAt > now ? docs[i].freeAt - now : 0;
        if (w < best) best = w;
    }
    return best;
}

static int avgConsult(void) {
    int s = 0;
    for (int i = 0; i < ndocs; i++) s += docs[i].avg;
    return s / ndocs;
}

/* ------------------------- core operations ------------------------- */
static void markMissed(void) {
    for (int i = 0; i < acount; i++)
        if (appts[i].st == BOOKED && slotTime(appts[i].slot) + GRACE < now)
            appts[i].st = MISSED;
}

static void registerPatient(void) {
    char name[40], sym[80];
    readStr("Patient name: ", name, sizeof name);
    if (!name[0]) { puts("Name required."); return; }
    readStr("Symptoms: ", sym, sizeof sym);
    printf("Registered. Patient ID = %d\n", addPatient(name, sym));
}

static int pickPatient(void) {
    int id = readInt("Patient ID: ", 1001, 999999);
    if (!findPatient(id)) { puts("  No such patient. Register first."); return 0; }
    return id;
}

static void listDoctors(void) {
    puts("\n ID  Name                 Specialization   Avg(min)");
    for (int i = 0; i < ndocs; i++)
        printf(" %-3d %-20s %-16s %d\n", docs[i].id, docs[i].name, docs[i].spec, docs[i].avg);
}

static void bookAppointment(void) {
    int pid = pickPatient(); if (!pid) return;
    listDoctors();
    Doctor *d = findDoctor(readInt("Doctor ID: ", 1, 99));
    if (!d) { puts("  No such doctor."); return; }

    puts("Available slots (future/current only):");
    int any = 0;
    for (int s = 0; s < NSLOTS; s++)
        if (!d->slots[s] && slotTime(s) + SLOT_LEN > now) {
            char b[8]; fmt(slotTime(s), b); printf("  [%2d] %s\n", s, b); any = 1;
        }
    if (!any) { puts("  No free slots today."); return; }

    int s = readInt("Slot number: ", 0, NSLOTS - 1);
    if (d->slots[s] || slotTime(s) + SLOT_LEN <= now) { puts("  Slot not available."); return; }
    for (int i = 0; i < acount; i++)
        if (appts[i].pid == pid && appts[i].doc == d->id && appts[i].st == BOOKED) {
            puts("  Patient already has a booking with this doctor."); return;
        }
    d->slots[s] = pid;
    Appt *a = newAppt(); a->pid = pid; a->doc = d->id; a->slot = s; a->st = BOOKED;
    char b[8]; fmt(slotTime(s), b);
    printf("Booked: %s with %s at %s\n", pname(pid), d->name, b);
}

static void cancelAppointment(void) {
    int pid = pickPatient(); if (!pid) return;
    for (int i = 0; i < acount; i++)
        if (appts[i].pid == pid && appts[i].st == BOOKED) {
            Doctor *d = findDoctor(appts[i].doc);
            char b[8]; fmt(slotTime(appts[i].slot), b);
            printf("Cancel booking with %s at %s? (1=yes, 0=no): ", d->name, b);
            if (readInt("", 0, 1)) {
                d->slots[appts[i].slot] = 0;
                appts[i].st = CANCELLED;
                puts("Cancelled.");
            }
            return;
        }
    puts("  No active booking found.");
}

static void addWalkIn(void) {
    int pid;
    if (readInt("Existing patient? (1=yes, 0=new): ", 0, 1)) pid = pickPatient();
    else { registerPatient(); pid = patients[pcount - 1].id; }
    if (!pid) return;

    int em = readInt("Emergency? (1=yes, 0=no): ", 0, 1);
    enqueue(pid, em);

    int ahead = 0;                               /* patients before this one */
    for (Node *n = qhead; n && n->pid != pid; n = n->next) ahead++;
    int est = earliestFree() + ahead * avgConsult() / ndocs;
    char b[8]; fmt(now + est, b);
    printf("%s added%s. Ahead: %d. Estimated wait: %d min (about %s)\n",
           pname(pid), em ? " as EMERGENCY" : "", ahead, est, b);
}

static void record(Doctor *d, int pid, int ready, const char *kind) {
    int start = d->freeAt > now ? d->freeAt : now;
    int wait  = start - ready; if (wait < 0) wait = 0;
    char s[8], e[8]; fmt(start, s); fmt(start + d->avg, e);
    d->freeAt = start + d->avg; d->served++;
    totalWait += wait; servedCount++;
    printf("Serving %s (%s) with %s  %s-%s, waited %d min\n",
           pname(pid), kind, d->name, s, e, wait);
}

static void serveNext(void) {
    listDoctors();
    Doctor *d = findDoctor(readInt("Doctor ID: ", 1, 99));
    if (!d) { puts("  No such doctor."); return; }
    markMissed();

    /* 1. emergency at head of queue */
    if (qhead && qhead->emergency) {
        Node *n = dequeue(); record(d, n->pid, n->arrival, "EMERGENCY walk-in"); free(n); return;
    }
    /* 2. earliest due appointment of this doctor */
    int best = -1;
    for (int i = 0; i < acount; i++)
        if (appts[i].doc == d->id && appts[i].st == BOOKED && slotTime(appts[i].slot) <= now)
            if (best < 0 || appts[i].slot < appts[best].slot) best = i;
    if (best >= 0) {
        appts[best].st = SERVED;
        record(d, appts[best].pid, slotTime(appts[best].slot), "appointment"); return;
    }
    /* 3. normal walk-in */
    if (qhead) {
        Node *n = dequeue(); record(d, n->pid, n->arrival, "walk-in"); free(n); return;
    }
    puts("No patient waiting for this doctor right now.");
}

static void showQueue(void) {
    puts("\nWalk-in queue:");
    if (!qhead) { puts("  (empty)"); return; }
    int pos = 1;
    for (Node *n = qhead; n; n = n->next, pos++) {
        char b[8]; fmt(n->arrival, b);
        printf("  %d. %-20s %s  arrived %s\n", pos, pname(n->pid),
               n->emergency ? "EMERGENCY" : "normal   ", b);
    }
}

static void setClock(void) {
    int t = readTime("New time (hh:mm): ");
    if (t < now) { puts("  Clock cannot go backwards."); return; }
    now = t; markMissed();
    char b[8]; fmt(now, b); printf("Clock set to %s\n", b);
}

static void reports(void) {
    markMissed();
    char b[8]; fmt(now, b);
    printf("\n===== DAILY REPORT (time %s) =====\n", b);
    for (int i = 0; i < ndocs; i++) {
        printf("\nDr %s (%s) - served: %d\n", docs[i].name, docs[i].spec, docs[i].served);
        int cnt = 0;
        for (int j = 0; j < acount; j++) if (appts[j].doc == docs[i].id) {
            fmt(slotTime(appts[j].slot), b);
            printf("   %s  %-20s %s\n", b, pname(appts[j].pid), STATUS_TXT[appts[j].st]);
            if (appts[j].st != CANCELLED) cnt++;
        }
        printf("   Active appointments: %d\n", cnt);
    }
    printf("\nAverage waiting time: ");
    if (servedCount) printf("%.1f min over %d patients\n", (double)totalWait / servedCount, servedCount);
    else puts("n/a (no patients served)");

    int missed = 0;
    puts("Missed appointments:");
    for (int j = 0; j < acount; j++) if (appts[j].st == MISSED) {
        fmt(slotTime(appts[j].slot), b);
        printf("   %s (Dr %s, %s)\n", pname(appts[j].pid), findDoctor(appts[j].doc)->name, b);
        missed++;
    }
    if (!missed) puts("   none");
    printf("Total missed: %d\n", missed);
}

/* ------------------------------ main ------------------------------- */
static void addDoctor(const char *n, const char *s, int avg) {
    Doctor *d = &docs[ndocs];
    memset(d, 0, sizeof *d);
    d->id = ++ndocs; d->avg = avg; d->freeAt = OPEN_TIME;
    strcpy(d->name, n); strcpy(d->spec, s);
}

int main(void) {
    addDoctor("Sharma", "General", 10);
    addDoctor("Verma",  "Pediatrics", 15);
    addDoctor("Khan",   "Orthopedics", 20);

    for (;;) {
        char b[8]; fmt(now, b);
        printf("\n--- CLINIC MENU (clock %s) ---\n"
               "1 Register patient   2 Book appointment   3 Cancel appointment\n"
               "4 Add walk-in        5 Serve next         6 Show queue\n"
               "7 Reports            8 Set clock          9 List doctors   0 Exit\n", b);
        switch (readInt("Choice: ", 0, 9)) {
            case 1: registerPatient();   break;
            case 2: bookAppointment();   break;
            case 3: cancelAppointment(); break;
            case 4: addWalkIn();         break;
            case 5: serveNext();         break;
            case 6: showQueue();         break;
            case 7: reports();           break;
            case 8: setClock();          break;
            case 9: listDoctors();       break;
            case 0:
                while (qhead) free(dequeue());
                free(patients); free(appts);
                return 0;
        }
    }
}
