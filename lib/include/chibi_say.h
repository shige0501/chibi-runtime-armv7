/* Japanese text to speech with chibi-yomi and chibi-tts. Text is UTF-8; audio is 16-bit mono at 24000 samples a second.
 * One speaker may be used by one thread at a time. */
#ifndef CHIBI_SAY_H
#define CHIBI_SAY_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define CHIBI_RATE 24000
typedef struct chibi_speaker chibi_speaker;

/* Called once a sentence. The samples are valid only during the call. Return 0 to go on, anything else to stop. */
typedef int (*chibi_audio)(void *user, const int16_t *samples, size_t count);

/* dir holds chibi-tts-int4.gguf, chibi-yomi-int4.gguf and words.tsv. voice is a name such as "mio"; speed 1 is normal.
 * The files stay mapped: replace them only by renaming, never by writing into them, while a speaker is open.
 * NULL on failure, with the reason in error (may be NULL). */
chibi_speaker *chibi_open(const char *dir, const char *voice, float speed, char *error, size_t error_size);

/* Reads the text aloud and returns when all of it was made. 0, or -1 if a sentence failed (the others are still read).
 * What has no Japanese reading, such as an emoji, is skipped and is not a failure. */
int chibi_say(const chibi_speaker *speaker, const char *text, chibi_audio audio, void *user, char *error, size_t error_size);

void chibi_close(chibi_speaker *speaker);

#ifdef __cplusplus
}
#endif
#endif
