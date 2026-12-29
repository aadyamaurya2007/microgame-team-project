#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <conio.h>
#define close closesocket
#else
#include <unistd.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#endif

#include <time.h>
#define N 25
#define R 12
#define MAXC 32

typedef struct { int on, r, c, sr, sc, dr, dc, box, carry, score; time_t stun;   /* carry: letter in hand or -1, score: letters locked at home */ } Player;
Player p[4];
char map[N][N];            /* _ outside, # wall, . middle, 0-3 = that player's home and gate */
int got[4][4];             /* got[i][j] = letters of j locked in i's home */
int shotR[4], shotC[4], shots[4];   /* where each bolt ended, and how many were fired */
int drop[N][N][4];         /* letters lying on the floor */
int count, tournament, roundOver, gameOver, total, joined, owner[4], roundNo;
time_t deadline;
char message[200];
const char *PHONE =
"<!doctype html><meta name=viewport content='width=device-width,initial-scale=1,user-scalable=no'><style>body{background:#0B101B;color:#fff;font:18px sans-serif;text-align:center;touch-action:none;user-select:none}button{width:30%;height:80px;margin:1%;font-size:22px;border-radius:14px}#a{background:#fca5a5}#a:enabled{background:#991b1b;color:#fff}</style>\n"
"<div>Player <select id=p><option value=0>A<option value=1>B<option value=2>C<option value=3>D</select></div><p id=s>connecting...</p><button onclick=\"go('j')\">JOIN</button><br>\n"
"<button onpointerdown=\"hold('w')\">UP</button><br><button onpointerdown=\"hold('a')\">LEFT</button><button onpointerdown=\"hold('s')\">DOWN</button><button onpointerdown=\"hold('d')\">RIGHT</button><br><button onclick=\"go('e')\">SNATCH</button><button onclick=\"go('f')\">DROP</button><button id=a disabled onclick=\"go('x')\">ATTACK</button>\n"
"<script>const u=+sessionStorage.u||1+Math.floor(Math.random()*1e9);sessionStorage.u=u;let H;function hold(k){clearInterval(H);go(k);H=setInterval(()=>go(k),150)}onpointerup=onpointercancel=()=>clearInterval(H);function go(k){fetch('/c?p='+p.value+'&k='+k+'&u='+u).then(r=>r.text()).then(t=>{let v=t.split('|');a.disabled=v[0]!='1';s.textContent=v[1]}).catch(()=>s.textContent='no connection')}setInterval(()=>go('n'),300)</script>\n";
const char *BOARD =
"<!doctype html><meta charset=utf-8><style>body{margin:0;background:#0B101B;color:#fff;font:20px sans-serif;text-align:center}canvas{width:min(95vw,82vh)}</style><div id=m></div><canvas id=v width=800 height=800></canvas>\n"
"<script>const x=v.getContext('2d'),U=32,C=['#f87171','#facc15','#4ade80','#c084fc'];let map='',round=0,S;\n"
"function T(t,c,r,f,z){x.fillStyle=f;x.font='bold '+z+'px sans-serif';x.textAlign='center';x.textBaseline='middle';x.fillText(t,c*U+16,r*U+16)}\n"
"function tile(l,c,r,edge){x.fillStyle='#0B101B';x.fillRect(c*U+3,r*U+3,26,26);x.strokeStyle=edge;x.lineWidth=2;x.strokeRect(c*U+3,r*U+3,26,26);if(l>=0)T('ABCD'[l],c,r,C[l],20)}\n"
"function draw(){x.clearRect(0,0,800,800);for(let i=0;i<625;i++){const k=map[i],c=i%25,r=i/25|0;if(!k||k=='_')continue;\n"
"x.fillStyle=k=='#'?'#38bdf8':k=='.'?'#162033':C[k]+'33';x.fillRect(c*U+1,r*U+1,30,30)}\n"
"x.strokeStyle='#38bdf8';x.lineWidth=5;x.beginPath();x.arc(400,400,398,0,7);x.stroke();\n"
"for(let i=0;i<4;i++){const[on,r,c,sr,sc,box,h,n,g0,g1,g2,g3]=S.slice(2+15*i,14+15*i);if(!on)continue;const d=Math.hypot(sr-12,sc-12),uy=(sr-12)/d,ux=(sc-12)/d,got=[g0,g1,g2,g3].flatMap((q,j)=>Array(q).fill(j));for(let k=0;k<8;k++){const t=(k%4-1.5)*1.1,row=k>>2;tile(k<box?i:-1,12+ux*(9.9+row*1.1)-uy*t,12+uy*(9.9+row*1.1)+ux*t,C[i]);tile(k<got.length?got[k]:-1,12+ux*(7.6+row*1.1)-uy*t,12+uy*(7.6+row*1.1)+ux*t,'#fff')}}\n"
"for(let j=62;j+2<S.length;j+=3)T('ABCD'[S[j+2]],S[j+1],S[j],C[S[j+2]],24);\n"
"for(let i=0;i<4;i++){const[on,r,c,,,,h]=S.slice(2+15*i,9+15*i);if(!on)continue;x.fillStyle=C[i];x.beginPath();x.arc(c*U+16,r*U+16,15,0,7);x.fill();T('ABCD'[i],c,r,'#0B101B',20);if(h>=0){x.fillStyle='#fff';x.fillRect(c*U+18,r*U-4,18,18);T('ABCD'[h],c+.35,r-.35,C[h],16)}}}\n"
"async function poll(){try{const[a,b]=(await(await fetch('/state')).text()).split('|');S=a.split(' ').map(Number);if(S[0]!=round){map=await(await fetch('/map')).text();round=S[0]}\n"
"m.textContent=b+'  ⏱ '+(S[1]/60|0)+':'+String(S[1]%60).padStart(2,'0');draw()}catch(e){m.textContent='no connection'}setTimeout(poll,60)}poll()</script>\n";

void startRound(void) {
    /* direction of each home from the centre, as (row, column) */
    static const double dir[3][4][2] = {
        {{0,-1}, {0,1}},
        {{-.5,.866}, {1,0}, {-.5,-.866}},
        {{-.707,.707}, {.707,.707}, {.707,-.707}, {-.707,-.707}}
    };
    static const double wall[3] = {5, 6, 6.5};
    int id[4], n = 0;
    for (int i = 0; i < 4; i++)
        if (p[i].on) id[n++] = i;
    double h = wall[n - 2];
    memset(drop, 0, sizeof drop);
    memset(got, 0, sizeof got);
    for (int r = 0; r < N; r++)
        for (int c = 0; c < N; c++) {
            int y = r - R, x = c - R, inside = 0;
            map[r][c] = y * y + x * x > R * R + R ? '_' : '.';
            if (map[r][c] == '_') continue;
            for (int s = 0; s < n; s++) {
                double out = y * dir[n - 2][s][0] + x * dir[n - 2][s][1];
                double side = x * dir[n - 2][s][0] - y * dir[n - 2][s][1];
                if (out < h - 0.7) continue;
                int gate = out <= h + 0.7 && side >= -1.2 && side <= 1.2;
                map[r][c] = (inside++ || (out <= h + 0.7 && !gate)) ? '#' : '0' + id[s];
            }
        }
    /* cover in the middle */
    map[R][R] = map[R-3][R-3] = map[R-3][R+3] = map[R+3][R-3] = map[R+3][R+3] = '#';
    for (int s = 0; s < n; s++) {
        int i = id[s];
        double dy = dir[n - 2][s][0], dx = dir[n - 2][s][1], mid = (h + R) / 2;
        p[i] = (Player){ .on = 1, .box = 8, .carry = -1,
            .r = (int)(R + dy * (R - 1) + .5), .c = (int)(R + dx * (R - 1) + .5),
            .sr = (int)(R + dy * mid + .5), .sc = (int)(R + dx * mid + .5),
            .dr = dy > .4 ? -1 : dy < -.4 ? 1 : 0, .dc = dy > .4 || dy < -.4 ? 0 : dx > 0 ? -1 : 1 };
    }
    roundNo++;
    roundOver = 0;
    deadline = time(NULL) + n * 60;          /* 4, 3 or 2 minutes */
    snprintf(message, sizeof message, "Round with %d players. GO!", n);
}

int playerAt(int r, int c) {
    for (int i = 0; i < 4; i++)
        if (p[i].on && p[i].r == r && p[i].c == c) return i;
    return -1;
}

int canEnter(int i, int r, int c) {
    if (r < 0 || r >= N || c < 0 || c >= N || map[r][c] == '_' || map[r][c] == '#') return 0;
    if (playerAt(r, c) >= 0) return 0;
    int home = map[r][c] - '0';
    if (map[r][c] != '.' && home != i)       /* only one visitor in a home at a time */
        for (int k = 0; k < 4; k++)
            if (k != i && k != home && p[k].on && map[p[k].r][p[k].c] == map[r][c]) return 0;
    return 1;
}

int inFront(int i) {
    return playerAt(p[i].r + p[i].dr, p[i].c + p[i].dc);
}

/* w = player who completed the goal, or -1 when time runs out */
void finishRound(int w) {
    int rank[4], n = 0;
    for (int i = 0; i < 4; i++) {
        if (!p[i].on) continue;
        int k = n++;
        while (k > 0 && (i == w || (rank[k-1] != w && p[i].score > p[rank[k-1]].score))) { rank[k] = rank[k-1]; k--; }
        rank[k] = i;
    }
    roundOver = 1;
    int len = snprintf(message, sizeof message, "Ranking:");
    for (int k = 0; k < n; k++)
        len += snprintf(message + len, sizeof message - len, " %d.%c", k + 1, 'A' + rank[k]);
    if (!tournament || n == 2) {
        gameOver = 1;
        if (w < 0 && !tournament && p[rank[0]].score == p[rank[1]].score)
            snprintf(message + len, sizeof message - len, ". It is a draw!");
        else snprintf(message + len, sizeof message - len, ". %c wins!", 'A' + rank[0]);
        return;
    }
    p[rank[n - 1]].on = 0;
    count--;
    snprintf(message + len, sizeof message - len, ". %c is out. Press Enter.", 'A' + rank[n - 1]);
}

void show(void) {
    printf("\033[H\033[2J");
    for (int r = 0; r < N; r++) {
        for (int c = 0; c < N; c++) {
            int who = playerAt(r, c);
            printf("%c ", who >= 0 ? 'A' + who : map[r][c] == '#' ? '#' : map[r][c] == '.' ? '.' : ' ');
        }
        printf("\n");
    }
    printf("%s\nGame screen: http://localhost:8080/board   Phones: http://<laptop-ip>:8080\n", message);
    fflush(stdout);
}

void join(int i, int id) {
    if (i >= total || owner[i]) return;
    for (int k = 0; k < total; k++)
        if (owner[k] == id) return;
    owner[i] = id;
    if (++joined < total) snprintf(message, sizeof message, "Waiting: %d of %d joined", joined, total);
    else { snprintf(message, sizeof message, "All joined. GO!"); deadline = time(NULL) + total * 60; }
    show();
}

/* reaching your own home locks an enemy letter, or returns your own */
void deliver(int i) {
    if (p[i].carry < 0 || map[p[i].r][p[i].c] != '0' + i) return;
    if (p[i].carry == i) p[i].box++; else { p[i].score++; got[i][p[i].carry]++; }
    p[i].carry = -1;
}

/* an opponent within 2 blocks, both in the middle, with no wall between */
int target(int i) {
    if (!p[i].on || map[p[i].r][p[i].c] != '.') return -1;
    for (int v = 0; v < 4; v++) {
        if (v == i || !p[v].on || map[p[v].r][p[v].c] != '.' || time(NULL) < p[v].stun) continue;
        int dr = p[v].r - p[i].r, dc = p[v].c - p[i].c;
        if (abs(dr) + abs(dc) > 2) continue;
        if (abs(dr) == 2 || abs(dc) == 2) {
            if (map[p[i].r + dr / 2][p[i].c + dc / 2] == '#') continue;
        } else if (dr && dc && map[p[i].r][p[v].c] == '#' && map[p[v].r][p[i].c] == '#') continue;
        return v;
    }
    return -1;
}

void attack(int i) {
    int v = target(i);
    if (v < 0) return;
    shotR[i] = p[v].r;
    shotC[i] = p[v].c;
    shots[i]++;
    if (p[v].carry >= 0) drop[p[v].r][p[v].c][p[v].carry]++;
    p[v].carry = -1;
    p[v].stun = time(NULL) + 2;
}

void snatch(int i) {
    if (p[i].carry >= 0) return;                         /* one letter at a time */
    for (int j = 0; j < 4; j++)
        if (drop[p[i].r][p[i].c][j]) { drop[p[i].r][p[i].c][j]--; p[i].carry = j; return; }
    int j = map[p[i].r][p[i].c] - '0';                   /* whose home am I in? */
    if (map[p[i].r][p[i].c] != '.' && j != i && p[j].box > 0) { p[j].box--; p[i].carry = j; }
}

void act(int i, char key) {
    int dr = (key == 's') - (key == 'w'), dc = (key == 'd') - (key == 'a');
    if (joined < total || !p[i].on || roundOver || time(NULL) < p[i].stun) return;
    if (!(dr || dc || key == 'e' || key == 'f' || key == 'x')) return;
    if (dr || dc) {
        p[i].dr = dr;
        p[i].dc = dc;
        if (canEnter(i, p[i].r + dr, p[i].c + dc)) { p[i].r += dr; p[i].c += dc; }
    } else if (key == 'e') snatch(i);
    else if (key == 'x') attack(i);
    else if (p[i].carry >= 0) {                          /* drop where you stand */
        drop[p[i].r][p[i].c][p[i].carry]++;
        p[i].carry = -1;
    }
    deliver(i);
    if (p[i].score >= 8) finishRound(i);
    show();
}

void reply(int fd, const char *type, const char *body) {
    char head[200];
    int n = snprintf(head, sizeof head,
        "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
        type, strlen(body));
    send(fd, head, n, 0);
    send(fd, body, strlen(body), 0);
}

void handle(int fd) {
    static char out[16000], last[16000], lastMap[N * N + 1];
    char req[2048], key;
    int n = recv(fd, req, sizeof req - 1, 0), i, id, len;
    if (n <= 0) return;
    req[n] = '\0';
    if (sscanf(req, "GET /c?p=%d&k=%c&u=%d", &i, &key, &id) == 3 && id > 0 && i >= 0 && i < 4) {
        if (key == 'j') join(i, id);
        else if (owner[i] == id) act(i, key);
        snprintf(out, sizeof out, "%d|%s Carrying: %c. Locked: %d of 8. %s",
                 owner[i] == id && joined == total && !roundOver && target(i) >= 0,
                 !p[i].on ? "You are out." : owner[i] == id ? "You joined." : owner[i] ? "Letter taken." : "Press JOIN.",
                 p[i].carry < 0 ? '-' : 'A' + p[i].carry, p[i].score, message);
        reply(fd, "text/plain", out);
    } else if (strncmp(req, "GET /state", 10) == 0) {
        if (!roundOver || gameOver) {                    /* otherwise keep the finished board */
            long left = joined < total ? total * 60 : (long)(deadline - time(NULL));
            len = snprintf(last, sizeof last, "%d %ld", roundNo, left > 0 && !roundOver ? left : 0);
            for (int k = 0; k < 4; k++)
                len += snprintf(last + len, sizeof last - len, " %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d",
                                p[k].on, p[k].r, p[k].c, p[k].sr, p[k].sc, p[k].box, p[k].carry, p[k].score, got[k][0], got[k][1], got[k][2], got[k][3], shotR[k], shotC[k], shots[k]);
            for (int r = 0; r < N; r++)
                for (int c = 0; c < N; c++)
                    for (int j = 0; j < 4; j++)
                        if (drop[r][c][j]) len += snprintf(last + len, sizeof last - len, " %d %d %d", r, c, j);
            memcpy(lastMap, map, N * N);
        }
        snprintf(out, sizeof out, "%.15000s|%s", last, message);
        reply(fd, "text/plain", out);
    } else if (strncmp(req, "GET /map", 8) == 0) reply(fd, "text/plain", lastMap);
    else if (strncmp(req, "GET /board", 10) == 0) reply(fd, "text/html; charset=utf-8", BOARD);
    else reply(fd, "text/html", PHONE);
}

int ask(const char *question, int low, int high) {
    char line[32];
    int v;
    while (1) {
        printf("%s", question);
        fflush(stdout);
        if (!fgets(line, sizeof line, stdin)) exit(0);
        if (sscanf(line, "%d", &v) == 1 && v >= low && v <= high) return v;
        printf("Please type a number from %d to %d.\n", low, high);
    }
}

int main(void) {
    count = ask("How many players (2-4)? ", 2, 4);
    if (count > 2) tournament = ask("1) Single match  2) Tournament : ", 1, 2) == 2;
    for (int i = 0; i < count; i++) p[i].on = 1;
    total = count;
    startRound();
    snprintf(message, sizeof message, "Waiting: 0 of %d joined", total);

#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 1;
#endif
    int server = socket(AF_INET, SOCK_STREAM, 0), yes = 1, client[MAXC], next = 0, keyboard = 1;
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8080);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
#ifndef _WIN32
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes, sizeof yes);
#endif
    if (bind(server, (struct sockaddr *)&addr, sizeof addr) < 0 || listen(server, 16) < 0) {
        perror("server");
        return 1;
    }
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN);
#endif
    for (int k = 0; k < MAXC; k++) client[k] = -1;
    show();
    while (1) {
        fd_set set;
        int max = server;
        FD_ZERO(&set);
        FD_SET(server, &set);
#ifndef _WIN32
        if (keyboard) FD_SET(0, &set);
#endif
        for (int k = 0; k < MAXC; k++)
            if (client[k] >= 0) { FD_SET(client[k], &set); if (client[k] > max) max = client[k]; }
        struct timeval wait = {0, 100000};   /* also check the keyboard 10 times a second */
        if (select(max + 1, &set, NULL, NULL, &wait) < 0) continue;
        int enter = 0;
#ifdef _WIN32
        while (keyboard && _kbhit())
            if (_getch() == '\r') enter = 1;
#else
        if (keyboard && FD_ISSET(0, &set)) {
            char buf[64];
            if (read(0, buf, sizeof buf) <= 0) keyboard = 0;
            else enter = 1;
        }
#endif
        if (enter && roundOver && !gameOver) { startRound(); show(); }
        if (!roundOver && joined == total && time(NULL) >= deadline) { finishRound(-1); show(); }
        for (int k = 0; k < MAXC; k++)
            if (client[k] >= 0 && FD_ISSET(client[k], &set)) { handle(client[k]); close(client[k]); client[k] = -1; }
        if (FD_ISSET(server, &set)) {
            int fd = accept(server, NULL, NULL);
            if (fd < 0) continue;
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char *)&yes, sizeof yes);
            if (client[next] >= 0) close(client[next]);
            client[next] = fd;
            next = (next + 1) % MAXC;
        }
    }
}