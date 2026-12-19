// shadPS4 HTTP status, request and URI helpers. This surface intentionally
// has no TLS verification switches, private options or certificate operations.
#include <stdbool.h>
#include <stdint.h>

typedef struct OrbisHttpUriElement {
    bool opaque;
    char *scheme, *username, *password, *hostname, *path, *query, *fragment;
    uint16_t port;
    uint8_t reserved[10];
} OrbisHttpUriElement;

typedef void *OrbisHttpEpollHandle;
typedef struct OrbisHttpNBEvent {
    uint32_t events, eventDetail;
    int32_t id;
    void *userArg;
} OrbisHttpNBEvent;

int32_t sceHttpRedirectCacheFlush(int32_t context);
int32_t sceHttpWaitRequest(OrbisHttpEpollHandle epoll, OrbisHttpNBEvent *events, int32_t capacity, int32_t timeout);
int32_t sceHttpSetRecvBlockSize(int32_t id, uint32_t bytes);
int32_t sceHttpGetAcceptEncodingGZIPEnabled(int32_t id, int32_t *enabled);
int32_t sceHttpSetDefaultAcceptEncodingGZIPEnabled(int32_t context, int32_t enabled);
int32_t sceHttpSetAcceptEncodingGZIPEnabled(int32_t id, int32_t enabled);
int32_t sceHttpCreateEpoll(int32_t context, OrbisHttpEpollHandle *epoll);
int32_t sceHttpDestroyEpoll(int32_t context, OrbisHttpEpollHandle epoll);
int32_t sceHttpGetEpoll(int32_t id, OrbisHttpEpollHandle *epoll, void **state);
int32_t sceHttpSetEpoll(int32_t id, OrbisHttpEpollHandle epoll, void *state);
int32_t sceHttpUnsetEpoll(int32_t id);
int32_t sceHttpAbortWaitRequest(OrbisHttpEpollHandle epoll);
int32_t sceHttpSetNonblock(int32_t id, int32_t enabled);
int32_t sceHttpTryGetNonblock(int32_t id, int32_t *enabled);
int32_t sceHttpTrySetNonblock(int32_t id, int32_t enabled);
int32_t sceHttpReadData(int32_t id, void *destination, uint64_t bytes);
int32_t sceHttpAbortRequestForce(int32_t id);
int32_t sceHttpSetResponseHeaderMaxSize(int32_t id, uint64_t size);
int32_t sceHttpSetInflateGZIPEnabled(int32_t id, int32_t enabled);
int32_t sceHttpRemoveRequestHeader(int32_t id, const char *header);
int32_t sceHttpSetAutoRedirect(int32_t id, int32_t enabled);
int32_t sceHttpSetResolveRetry(int32_t id, int32_t count);
int32_t sceHttpSetRecvTimeOut(int32_t id, uint32_t micros);
int32_t sceHttpParseStatusLine(const char *line, uint64_t length, int32_t *major, int32_t *minor,
                              int32_t *code, const char **reason, uint64_t *reasonLength);
int32_t sceHttpParseResponseHeader(const char *header, uint64_t length, const char *name,
                                   const char **value, uint64_t *valueLength);
int32_t sceHttpUriBuild(char *output, uint64_t *required, uint64_t capacity,
                        const OrbisHttpUriElement *source, uint32_t options);
int32_t sceHttpUriEscape(char *output, uint64_t *required, uint64_t capacity, const char *text);
int32_t sceHttpUriMerge(char *output, char *url, char *relative, uint64_t *required,
                        uint64_t capacity, uint32_t options);
int32_t sceHttpUriParse(OrbisHttpUriElement *result, const char *uri, void *pool,
                        uint64_t *required, uint64_t capacity);
int32_t sceHttpUriSweepPath(char *output, const char *text, uint64_t size);
int32_t sceHttpUriUnescape(char *output, uint64_t *required, uint64_t capacity, const char *text);
