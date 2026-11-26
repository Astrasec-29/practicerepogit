#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Windows and Linux/Mac use different socket libraries.
   This block picks the right one for your system. */
#ifdef _WIN32
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #define CLOSESOCKET closesocket
#else
  #include <unistd.h>
  #include <sys/types.h>
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #define CLOSESOCKET close
  typedef int SOCKET;
  #define INVALID_SOCKET (-1)
#endif

#define PORT 5000
#define MAX_STUDENTS 100
#define BUF_SIZE 8192
#define DB_FILE "students.txt"

/* A student record: this is a "struct", a way to group related data */
typedef struct {
    int rollno;
    char name[50];
    int marks;
} Student;

Student students[MAX_STUDENTS];  /* our "database" in memory */
int count = 0;                   /* how many students we have */

/* ---------- File storage ---------- */

/* Read students from students.txt when the server starts */
void load_students(void) {
    FILE *fp = fopen(DB_FILE, "r");
    if (fp == NULL) return;  /* no file yet, so start empty */

    while (count < MAX_STUDENTS &&
           fscanf(fp, "%d,%49[^,],%d\n",
                  &students[count].rollno,
                  students[count].name,
                  &students[count].marks) == 3) {
        count++;
    }
    fclose(fp);
}

/* Write all students back to students.txt */
void save_students(void) {
    FILE *fp = fopen(DB_FILE, "w");
    if (fp == NULL) return;

    for (int i = 0; i < count; i++) {
        fprintf(fp, "%d,%s,%d\n",
                students[i].rollno, students[i].name, students[i].marks);
    }
    fclose(fp);
}

/* ---------- Helpers ---------- */

/* Find a field like "rollno=101" in a form body and copy its value into out.
   Handles + (space) and %XX (special characters) so names like "Ravi Kumar" work. */
int get_field(const char *body, const char *key, char *out, size_t outsize) {
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "%s=", key);

    const char *p = body;
    while ((p = strstr(p, pattern)) != NULL) {
        if (p == body || *(p - 1) == '&') break;  /* make sure it's a whole key */
        p++;
    }
    if (p == NULL) return 0;

    p += strlen(pattern);
    size_t j = 0;
    while (*p != '\0' && *p != '&' && j < outsize - 1) {
        if (*p == '+') {
            out[j++] = ' ';
        } else if (*p == '%' && p[1] != '\0' && p[2] != '\0') {
            char hex[3] = { p[1], p[2], '\0' };
            out[j++] = (char)strtol(hex, NULL, 16);
            p += 2;
        } else {
            out[j++] = *p;
        }
        p++;
    }
    out[j] = '\0';
    return 1;
}

size_t get_content_length(const char *headers) {
    const char *line = strstr(headers, "\r\n");
    while (line != NULL) {
        line += 2;
        if (*line == '\r' || *line == '\0') break;

        const char *line_end = strstr(line, "\r\n");
        if (line_end == NULL) break;

        const char *colon = memchr(line, ':', (size_t)(line_end - line));
        if (colon != NULL && colon - line == 14) {
            const char name[] = "content-length";
            size_t i;
            for (i = 0; i < sizeof(name) - 1; i++) {
                if (tolower((unsigned char)line[i]) != name[i]) break;
            }
            if (i == sizeof(name) - 1) {
                const char *value = colon + 1;
                while (*value == ' ' || *value == '\t') value++;
                return (size_t)strtoul(value, NULL, 10);
            }
        }

        line = line_end;
    }
    return 0;
}

/* Send an HTTP response with a JSON body */
void send_response(SOCKET client, int status, const char *status_text, const char *body) {
    char header[512];
    int len = (int)strlen(body);

    snprintf(header, sizeof(header),
             "HTTP/1.1 %d %s\r\n"
             "Content-Type: application/json\r\n"
             "Content-Length: %d\r\n"
             "Access-Control-Allow-Origin: *\r\n"
             "Access-Control-Allow-Methods: GET, POST, DELETE, OPTIONS\r\n"
             "Access-Control-Allow-Headers: Content-Type\r\n"
             "Connection: close\r\n"
             "\r\n",
             status, status_text, len);

    send(client, header, (int)strlen(header), 0);
    send(client, body, len, 0);
}

/* ---------- Route handlers ---------- */

/* GET /api/students : return all students as JSON */
void handle_get(SOCKET client) {
    static char json[BUF_SIZE * 4];
    strcpy(json, "[");

    for (int i = 0; i < count; i++) {
        char item[200];
        snprintf(item, sizeof(item),
                 "%s{\"rollno\":%d,\"name\":\"%s\",\"marks\":%d}",
                 i > 0 ? "," : "",
                 students[i].rollno, students[i].name, students[i].marks);
        strcat(json, item);
    }
    strcat(json, "]");

    send_response(client, 200, "OK", json);
}

/* POST /api/students : add a student (body: rollno=..&name=..&marks=..) */
void handle_post(SOCKET client, const char *body) {
    char rollno_s[20], name[50], marks_s[20];

    if (!get_field(body, "rollno", rollno_s, sizeof(rollno_s)) ||
        !get_field(body, "name", name, sizeof(name)) ||
        !get_field(body, "marks", marks_s, sizeof(marks_s))) {
        send_response(client, 400, "Bad Request",
                      "{\"error\":\"rollno, name and marks are required\"}");
        return;
    }

    int rollno = atoi(rollno_s);
    int marks = atoi(marks_s);

    if (marks < 0 || marks > 100) {
        send_response(client, 400, "Bad Request",
                      "{\"error\":\"marks must be between 0 and 100\"}");
        return;
    }

    for (int i = 0; i < count; i++) {
        if (students[i].rollno == rollno) {
            send_response(client, 409, "Conflict",
                          "{\"error\":\"roll number already exists\"}");
            return;
        }
    }

    if (count >= MAX_STUDENTS) {
        send_response(client, 400, "Bad Request",
                      "{\"error\":\"storage is full\"}");
        return;
    }

    students[count].rollno = rollno;
    snprintf(students[count].name, sizeof(students[count].name), "%s", name);
    students[count].marks = marks;
    count++;

    save_students();
    send_response(client, 201, "Created", "{\"message\":\"student added\"}");
}

/* DELETE /api/students/<rollno> : remove a student */
void handle_delete(SOCKET client, const char *path) {
    int rollno = atoi(path + strlen("/api/students/"));

    for (int i = 0; i < count; i++) {
        if (students[i].rollno == rollno) {
            /* shift the remaining students one place left */
            for (int j = i; j < count - 1; j++) {
                students[j] = students[j + 1];
            }
            count--;
            save_students();
            send_response(client, 200, "OK", "{\"message\":\"student deleted\"}");
            return;
        }
    }
    send_response(client, 404, "Not Found", "{\"error\":\"student not found\"}");
}

/* ---------- Main server loop ---------- */

int main(void) {
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif

    load_students();

    SOCKET server = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(PORT);

    bind(server, (struct sockaddr *)&addr, sizeof(addr));
    listen(server, 10);
    printf("Server running on http://localhost:%d\n", PORT);

    while (1) {
        SOCKET client = accept(server, NULL, NULL);
        if (client == INVALID_SOCKET) continue;

        char buf[BUF_SIZE];
        size_t received = 0;
        size_t expected_size = 0;
        char *header_end = NULL;
        int request_too_large = 0;

        while (received < sizeof(buf) - 1) {
            int n = recv(client, buf + received,
                         (int)(sizeof(buf) - 1 - received), 0);
            if (n <= 0) break;

            received += (size_t)n;
            buf[received] = '\0';
            header_end = strstr(buf, "\r\n\r\n");
            if (header_end == NULL) continue;

            size_t header_size = (size_t)(header_end - buf) + 4;
            size_t content_length = get_content_length(buf);
            if (content_length > sizeof(buf) - 1 - header_size) {
                send_response(client, 413, "Payload Too Large",
                              "{\"error\":\"request body is too large\"}");
                request_too_large = 1;
                break;
            }

            expected_size = header_size + content_length;
            if (received >= expected_size) break;
        }

        if (request_too_large) {
            CLOSESOCKET(client);
            continue;
        }
        if (header_end == NULL || received < expected_size) {
            send_response(client, 400, "Bad Request",
                          "{\"error\":\"incomplete request\"}");
            CLOSESOCKET(client);
            continue;
        }

        /* First line looks like: "GET /api/students HTTP/1.1" */
        char method[16], path[256];
        sscanf(buf, "%15s %255s", method, path);

        /* The body comes after the blank line that ends the headers */
        const char *body = strstr(buf, "\r\n\r\n");
        body = body ? body + 4 : "";

        printf("%s %s\n", method, path);

        if (strcmp(method, "OPTIONS") == 0) {
            send_response(client, 204, "No Content", "");   /* CORS preflight */
        } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/students") == 0) {
            handle_get(client);
        } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/students") == 0) {
            handle_post(client, body);
        } else if (strcmp(method, "DELETE") == 0 && strncmp(path, "/api/students/", 14) == 0) {
            handle_delete(client, path);
        } else {
            send_response(client, 404, "Not Found", "{\"error\":\"route not found\"}");
        }

        CLOSESOCKET(client);
    }

    CLOSESOCKET(server);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
Hi my name is imam godi