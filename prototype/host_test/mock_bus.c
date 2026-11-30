#include "mock_bus.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void append(mock_bus_t *mock, const char *format, ...)
{
    char line[256];
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (mock->length + (size_t)n + 2 > mock->capacity) {
        mock->capacity = (mock->capacity + (size_t)n + 2) * 2;
        mock->trace = realloc(mock->trace, mock->capacity);
        if (mock->trace == NULL) {
            abort();
        }
    }
    memcpy(mock->trace + mock->length, line, (size_t)n);
    mock->length += (size_t)n;
    mock->trace[mock->length++] = '\n';
    mock->trace[mock->length] = '\0';
}

// Returns the start of the last line, or NULL.
static char *last_line(mock_bus_t *mock)
{
    if (mock->length == 0) {
        return NULL;
    }
    size_t i = mock->length - 1;  // trailing newline
    while (i > 0 && mock->trace[i - 1] != '\n') {
        --i;
    }
    return mock->trace + i;
}

static void drop_last_line(mock_bus_t *mock)
{
    char *line = last_line(mock);
    if (line != NULL) {
        mock->length = (size_t)(line - mock->trace);
        mock->trace[mock->length] = '\0';
    }
}

static int call(mock_bus_t *mock)
{
    ++mock->calls;
    return mock->fail_at_call != 0 && mock->calls == mock->fail_at_call ? -1 : 0;
}

static void end_wait(mock_bus_t *mock)
{
    mock->in_wait = false;
}

static int m_command(void *ctx, uint8_t value)
{
    mock_bus_t *mock = ctx;
    end_wait(mock);
    if (call(mock) != 0) {
        return -1;
    }
    append(mock, "command 0x%02x", value);
    return 0;
}

static int m_data(void *ctx, uint8_t value)
{
    mock_bus_t *mock = ctx;
    end_wait(mock);
    if (call(mock) != 0) {
        return -1;
    }
    char *line = last_line(mock);
    if (line != NULL && strncmp(line, "data ", 5) == 0) {
        // Extend the previous data line: replace its newline.
        mock->length -= 1;
        mock->trace[mock->length] = '\0';
        char suffix[8];
        snprintf(suffix, sizeof(suffix), " %02x", value);
        append(mock, "%s", suffix);
        return 0;
    }
    append(mock, "data %02x", value);
    return 0;
}

static int m_stream_begin(void *ctx)
{
    mock_bus_t *mock = ctx;
    end_wait(mock);
    if (call(mock) != 0) {
        return -1;
    }
    mock->streaming = true;
    mock->cs_released = false;
    mock->stream_count = 0;
    mock->stream_uniform = true;
    mock->stream_matches_frame = mock->expected_frame != NULL;
    return 0;
}

static int m_stream_write(void *ctx, const uint8_t *bytes, size_t count)
{
    mock_bus_t *mock = ctx;
    if (!mock->streaming || call(mock) != 0) {
        return -1;
    }
    for (size_t i = 0; i < count; ++i) {
        const size_t at = mock->stream_count + i;
        if (at == 0) {
            mock->stream_first = bytes[i];
        } else if (bytes[i] != mock->stream_first) {
            mock->stream_uniform = false;
        }
        if (mock->stream_matches_frame &&
            (at >= HICHI_EPD_FRAME_BYTES || mock->expected_frame[at] != bytes[i])) {
            mock->stream_matches_frame = false;
        }
    }
    mock->stream_count += count;
    return 0;
}

static int m_stream_end(void *ctx)
{
    mock_bus_t *mock = ctx;
    mock->cs_released = true;
    if (!mock->streaming) {
        return -1;
    }
    mock->streaming = false;
    if (mock->stream_matches_frame && mock->stream_count == HICHI_EPD_FRAME_BYTES) {
        append(mock, "stream %zu frame", mock->stream_count);
    } else if (mock->stream_uniform && mock->stream_count > 0) {
        append(mock, "stream %zu fill=%02x", mock->stream_count, mock->stream_first);
    } else {
        append(mock, "stream %zu other", mock->stream_count);
    }
    return call(mock);
}

static void m_set_reset(void *ctx, int level)
{
    mock_bus_t *mock = ctx;
    end_wait(mock);
    append(mock, "gpio 7 %d", level);
}

static void m_set_board_enable(void *ctx, int level)
{
    mock_bus_t *mock = ctx;
    end_wait(mock);
    append(mock, "gpio 3 %d", level);
}

static int m_busy_level(void *ctx)
{
    mock_bus_t *mock = ctx;
    if (!mock->in_wait) {
        // A wait starts with a 1 ms pre-sample delay; fold it into wait_busy.
        char *line = last_line(mock);
        if (line == NULL || strcmp(line, "delay 1\n") != 0) {
            mock->pre_delay_missing = true;
        } else {
            drop_last_line(mock);
        }
        append(mock, "wait_busy");
        mock->in_wait = true;
        mock->polls_left = mock->busy_polls;
    }
    if (mock->busy_forever) {
        return 0;
    }
    if (mock->polls_left > 0) {
        --mock->polls_left;
        return 0;
    }
    end_wait(mock);
    return 1;
}

static void m_delay_ms(void *ctx, uint32_t milliseconds)
{
    mock_bus_t *mock = ctx;
    mock->clock_us += (int64_t)milliseconds * 1000;
    if (!mock->in_wait) {
        append(mock, "delay %u", milliseconds);
    }
}

static int64_t m_now_us(void *ctx)
{
    return ((mock_bus_t *)ctx)->clock_us;
}

static void m_busy_report(void *ctx, const char *phase, uint32_t elapsed_ms, bool timed_out)
{
    (void)phase;
    (void)elapsed_ms;
    mock_bus_t *mock = ctx;
    if (timed_out) {
        ++mock->timeouts_reported;
    }
    end_wait(mock);
}

void mock_bus_init(mock_bus_t *mock)
{
    *mock = (mock_bus_t){
        .bus = {
            .ctx = mock,
            .command = m_command,
            .data = m_data,
            .stream_begin = m_stream_begin,
            .stream_write = m_stream_write,
            .stream_end = m_stream_end,
            .set_reset = m_set_reset,
            .set_board_enable = m_set_board_enable,
            .busy_level = m_busy_level,
            .delay_ms = m_delay_ms,
            .now_us = m_now_us,
            .busy_report = m_busy_report,
        },
        .busy_polls = 3,
        .cs_released = true,
    };
}

void mock_bus_free(mock_bus_t *mock)
{
    free(mock->trace);
    mock->trace = NULL;
}
