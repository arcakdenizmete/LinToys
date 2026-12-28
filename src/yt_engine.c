#define _GNU_SOURCE
#include "yt_engine.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void trim_end(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
}

static void sanitize_arg(const char *in, char *out, size_t out_len) {
    size_t j = 0;
    for (size_t i = 0; in && in[i] && j + 1 < out_len; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c == '\'' || c == '"' || c == '`' || c == '$' || c == ';' || c == '|' || c == '\n' || c == '\r') {
            continue;
        }
        out[j++] = (char)c;
    }
    out[j] = '\0';
}

static bool resolve_ytdlp_bin(char *out, size_t out_len) {
    if (system("command -v yt-dlp >/dev/null 2>&1") == 0) {
        snprintf(out, out_len, "yt-dlp");
        return true;
    }
    const char *home = getenv("HOME");
    if (home) {
        char p[512];
        snprintf(p, sizeof(p), "%s/.local/bin/yt-dlp", home);
        if (access(p, X_OK) == 0) {
            snprintf(out, out_len, "%s", p);
            return true;
        }
    }
    return false;
}

static int run_ytdlp_list(const char *target, int max_count, YtVideoItem *out) {
    char bin[512];
    if (!resolve_ytdlp_bin(bin, sizeof(bin))) return 0;

    char cmd[1024];
    snprintf(cmd, sizeof(cmd),
             "'%s' --flat-playlist --no-warnings --playlist-end %d "
             "--print \"%%(id)s\t%%(title)s\t%%(channel)s\t%%(duration_string)s\" '%s' 2>/dev/null",
             bin, max_count, target);

    FILE *p = popen(cmd, "r");
    if (!p) return 0;

    int count = 0;
    char line[512];
    while (fgets(line, sizeof(line), p) && count < max_count) {
        trim_end(line);
        if (!line[0]) continue;
        char *c1 = strchr(line, '\t');
        if (!c1) continue;
        *c1 = '\0';
        char *c2 = strchr(c1 + 1, '\t');
        char *c3 = c2 ? strchr(c2 + 1, '\t') : NULL;
        if (c2) *c2 = '\0';
        if (c3) *c3 = '\0';

        const char *id = line;
        const char *title = c1 + 1;
        const char *chan = (c2 && *(c2 + 1) && strcmp(c2 + 1, "NA") != 0) ? (c2 + 1) : "YouTube";
        const char *dur = (c3 && *(c3 + 1) && strcmp(c3 + 1, "NA") != 0) ? (c3 + 1) : "Live/Auto";

        if (!id[0] || !title[0]) continue;
        snprintf(out[count].id, sizeof(out[count].id), "%s", id);
        snprintf(out[count].title, sizeof(out[count].title), "%s", title);
        snprintf(out[count].channel, sizeof(out[count].channel), "%s", chan);
        snprintf(out[count].duration, sizeof(out[count].duration), "%s", dur);
        count++;
    }
    pclose(p);
    return count;
}

int yt_engine_search(const char *query, YtVideoItem *out, int max_count) {
    char safe[256];
    sanitize_arg(query, safe, sizeof(safe));
    trim_end(safe);
    if (!safe[0]) return 0;
    char target[320];
    snprintf(target, sizeof(target), "ytsearch%d:%s", max_count, safe);
    return run_ytdlp_list(target, max_count, out);
}

int yt_engine_home_feed(YtVideoItem *out, int max_count) {
    int n = run_ytdlp_list("https://www.youtube.com/feed/trending", max_count, out);
    if (n > 0) return n;
    return yt_engine_search("popular music tech gaming highlights", out, max_count);
}

int yt_engine_recommended(const char *video_id, const char *video_title, YtVideoItem *out, int max_count) {
    char safe_id[32];
    sanitize_arg(video_id, safe_id, sizeof(safe_id));
    if (strlen(safe_id) == 11) {
        /* YouTube Radio Mix (RD<id>) yields genuine YouTube recommended related videos */
        char mix_url[160];
        snprintf(mix_url, sizeof(mix_url), "https://www.youtube.com/watch?v=%s&list=RD%s", safe_id, safe_id);
        int n = run_ytdlp_list(mix_url, max_count, out);
        if (n > 1) return n;
    }
    if (video_title && *video_title) {
        return yt_engine_search(video_title, out, max_count);
    }
    return yt_engine_home_feed(out, max_count);
}
