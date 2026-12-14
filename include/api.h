
#ifndef API_H
#define API_H


#include <stddef.h>
#include <sqlite3.h>

#define API_METHOD_LENGTH 8
#define API_PATH_LENGTH 512
#define API_BODY_SIZE 65536
#define API_RESPONSE_SIZE 524288 /* big enough for CSV exports */
#define API_TOKEN_LENGTH 128

typedef struct {
    char method[API_METHOD_LENGTH];
    char path[API_PATH_LENGTH];
    char authorization[API_TOKEN_LENGTH];
    char body[API_BODY_SIZE];
} ApiRequest;

typedef struct {
    int status;
    char content_type[64];
    char filename[64]; /* set for downloads (CSV export) */
    char body[API_RESPONSE_SIZE];
} ApiResponse;

void api_handle_request(
    sqlite3 *db,
    const ApiRequest *request,
    ApiResponse *response
);

#endif
