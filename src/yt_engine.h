#ifndef LINTOYS_YT_ENGINE_H
#define LINTOYS_YT_ENGINE_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char id[32];
    char title[192];
    char channel[96];
    char duration[24];
} YtVideoItem;

/* Fetch YouTube search results using LinToys custom yt-dlp engine */
int yt_engine_search(const char *query, YtVideoItem *out, int max_count);

/* Fetch YouTube Home / Trending feed */
int yt_engine_home_feed(YtVideoItem *out, int max_count);

/* Fetch Recommended / Related videos for a given video ID and title */
int yt_engine_recommended(const char *video_id, const char *video_title, YtVideoItem *out, int max_count);

#ifdef __cplusplus
}
#endif

#endif
