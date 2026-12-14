#include "geometry.h"
#include "title.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do {                                        \
    if (!(test)) {                                              \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #test); \
        exit(EXIT_FAILURE);                                     \
    }                                                           \
} while (false)

static void test_monitors(void)
{
    char *left_names[] = {"DP-1", "left", "cloned"};
    char *right_names[] = {"eDP-1", "cloned", "1"};
    const Monitor monitors[] = {
        {{-1920, -100, 1920, 1080}, left_names, 3},
        {{0, 0, 1280, 720}, right_names, 3},
    };
    CHECK(monitor_for_window(monitors, 2, (Rect){-300, 0, 700, 400}) == 1);
    CHECK(monitor_for_window(monitors, 2, (Rect){-300, 0, 600, 400}) == 0);
    CHECK(monitor_for_window(monitors, 2, (Rect){1280, 500, 1, 1}) == 0);
    CHECK(monitor_target(monitors, 2, 0, "next") == 1);
    CHECK(monitor_target(monitors, 2, 1, "next") == 0);
    CHECK(monitor_target(monitors, 2, 1, "DP-1") == 0);
    CHECK(monitor_target(monitors, 2, 1, "left") == 0);
    CHECK(monitor_target(monitors, 2, 1, "1") == 1);
    CHECK(monitor_target(monitors, 2, 0, "cloned") == 2);
    CHECK(monitor_target(monitors, 2, 0, "absent") == 2);
    CHECK(monitor_target(monitors, 1, 0, "next") == 0);

    char *numeric_name[] = {"1"};
    const Monitor collision[] = {{{0}, numeric_name, 1}, {{0}, nullptr, 0}};
    CHECK(monitor_target(collision, 2, 0, "1") == 2);
}

static void test_relocation(void)
{
    const Rect source = {-1920, -100, 1920, 1080};
    const Rect target = {0, 240, 1280, 720};
    Point point = relocate_window((Rect){-1820, 50, 400, 300}, source, target);
    CHECK(point.x == 100 && point.y == 390);
    point = relocate_window((Rect){-320, 400, 400, 300}, source, target);
    CHECK(point.x == 880 && point.y == 660);
    point = relocate_window((Rect){-2000, -101, 400, 300}, source, target);
    CHECK(point.x == 0 && point.y == 240);
    point = relocate_window((Rect){-1820, 50, 1920, 1080}, source, target);
    CHECK(point.x == 0 && point.y == 240);
}

static void test_match(const char *title, size_t bytes, const char *query, bool expected)
{
    FoldedTitle haystack, needle;
    CHECK(title_fold(title, bytes, &haystack));
    CHECK(title_fold(query, strlen(query), &needle));
    CHECK(title_contains(haystack, needle) == expected);
    free(needle.text);
    free(haystack.text);
}

static void test_titles(void)
{
    const char text[] = "ИГРА: Straße / Σ";
    test_match(text, sizeof text - 1, "игра: STRASSE", true);
    test_match(text, sizeof text - 1, "ς", true);
    test_match(text, sizeof text - 1, "other title", false);
    test_match("\xff!", 2, "�!", true);
    test_match("a\0XYZ", 5, "xyz", true);
}

static void test_title_output(void)
{
    static const unsigned char title[] = "Игра\t\"x\"\\\n\033\x9b\xc2\x85";
    static const char expected[] = "\"Игра\\t\\\"x\\\"\\\\\\n\\u001b�\\u0085\"\n\"\"";
    FILE *stream = tmpfile();
    CHECK(stream != nullptr);
    title_print(stream, title, sizeof title - 1);
    fputc('\n', stream);
    title_print(stream, nullptr, 0);
    CHECK(fflush(stream) == 0);
    rewind(stream);
    char output[sizeof expected];
    CHECK(fread(output, 1, sizeof output, stream) == sizeof expected - 1);
    CHECK(memcmp(output, expected, sizeof expected - 1) == 0);
    CHECK(fclose(stream) == 0);
}

int main(void)
{
    test_monitors();
    test_relocation();
    test_titles();
    test_title_output();
    puts("Geometry and title tests passed.");
    return EXIT_SUCCESS;
}
