#define UNICODE
#define _UNICODE
#include <windows.h>
#include <windowsx.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>

#define MAX_QUESTIONS 500
#define MAX_Q_LEN 256
#define MAX_OPT_LEN 128
#define MAX_SCORE_RECORDS 2000
#define QUIZ_COUNT 10
#define SCORE_PER_Q 10
#define QUESTION_FILE "questions.txt"
#define SCORE_FILE "scores.txt"
#define IDC_PLAYER_NAME 1001
#define IDC_HISTORY_NAME 1002

typedef struct {
    char text[MAX_Q_LEN];
    char options[4][MAX_OPT_LEN];
    char answer;
} Question;

typedef struct {
    char time[32];
    char name[64];
    int score;
    int correct;
    int total;
} ScoreRecord;

typedef enum {
    VIEW_HOME,
    VIEW_QUIZ,
    VIEW_RESULT,
    VIEW_HISTORY
} View;

typedef struct {
    RECT rect;
    int valid;
} HitArea;

static Question questions[MAX_QUESTIONS];
static int question_count;
static int question_order[MAX_QUESTIONS];
static int quiz_index;
static int score;
static int correct_count;
static int selected_answer = -1;
static int quiz_answered;
static View current_view = VIEW_HOME;
static char player_name[64] = "";
static char history_name[64] = "";
static ScoreRecord history_records[MAX_SCORE_RECORDS];
static int history_count;
static int history_best;
static int history_average;

static HWND main_window;
static HWND player_edit;
static HWND history_edit;
static HFONT font_title;
static HFONT font_heading;
static HFONT font_body;
static HFONT font_small;
static HBRUSH brush_background;
static HBRUSH brush_edit;
static HitArea hit_start;
static HitArea hit_history;
static HitArea hit_home;
static HitArea hit_search;
static HitArea hit_again;
static HitArea hit_my_scores;
static HitArea hit_options[4];
static HitArea hit_next;
static int hovered_option = -1;
static int hovered_button;

#define BUTTON_START 1
#define BUTTON_HISTORY 2
#define BUTTON_HOME 3
#define BUTTON_SEARCH 4
#define BUTTON_AGAIN 5
#define BUTTON_MY_SCORES 6
#define BUTTON_NEXT 7

static COLORREF color_ink = RGB(28, 54, 46);
static COLORREF color_muted = RGB(111, 128, 119);
static COLORREF color_green = RGB(48, 126, 99);
static COLORREF color_green_dark = RGB(37, 98, 76);
static COLORREF color_pale = RGB(235, 244, 238);
static COLORREF color_bg = RGB(246, 248, 244);
static COLORREF color_line = RGB(224, 231, 225);
static COLORREF color_white = RGB(255, 255, 255);
static COLORREF color_red = RGB(183, 76, 67);

static void copy_string(char *dst, size_t size, const char *src)
{
    if (size == 0)
        return;
    snprintf(dst, size, "%s", src ? src : "");
}

static void trim(char *text)
{
    char *start = text;
    char *end;
    while (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n')
        ++start;
    if (start != text)
        memmove(text, start, strlen(start) + 1);
    end = text + strlen(text);
    while (end > text &&
           (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n'))
        *--end = '\0';
}

static void to_wide(const char *text, wchar_t *output, int capacity)
{
    int converted;
    if (capacity <= 0)
        return;
    output[0] = L'\0';
    if (!text || !*text)
        return;
    converted = MultiByteToWideChar(CP_UTF8, 0, text, -1, output, capacity);
    if (converted == 0)
        output[0] = L'\0';
}

static int from_wide(const wchar_t *text, char *output, int capacity)
{
    int converted;
    if (capacity <= 0)
        return 0;
    output[0] = '\0';
    converted = WideCharToMultiByte(CP_UTF8, 0, text, -1, output, capacity, NULL, NULL);
    if (converted == 0)
        output[0] = '\0';
    return converted;
}

static int parse_prefix(const char *line, const char *prefix, char *dst, int size)
{
    size_t prefix_size = strlen(prefix);
    if (strncmp(line, prefix, prefix_size) != 0)
        return 0;
    copy_string(dst, (size_t)size, line + prefix_size);
    trim(dst);
    return 1;
}

static int load_questions(void)
{
    FILE *file = fopen(QUESTION_FILE, "rb");
    char line[MAX_Q_LEN];
    Question current;
    int flags[6] = {0};
    int count = 0;

    if (!file)
        return 0;
    memset(&current, 0, sizeof(current));
    while (fgets(line, sizeof(line), file)) {
        trim(line);
        if (line[0] == '\0' || line[0] == '#') {
            if (flags[0] && flags[1] && flags[2] && flags[3] &&
                flags[4] && flags[5] && count < MAX_QUESTIONS)
                questions[count++] = current;
            memset(&current, 0, sizeof(current));
            memset(flags, 0, sizeof(flags));
            continue;
        }
        if (parse_prefix(line, "Q: ", current.text, MAX_Q_LEN))
            flags[0] = current.text[0] != '\0';
        else if (parse_prefix(line, "A: ", current.options[0], MAX_OPT_LEN))
            flags[1] = current.options[0][0] != '\0';
        else if (parse_prefix(line, "B: ", current.options[1], MAX_OPT_LEN))
            flags[2] = current.options[1][0] != '\0';
        else if (parse_prefix(line, "C: ", current.options[2], MAX_OPT_LEN))
            flags[3] = current.options[2][0] != '\0';
        else if (parse_prefix(line, "D: ", current.options[3], MAX_OPT_LEN))
            flags[4] = current.options[3][0] != '\0';
        else if (strncmp(line, "ANS:", 4) == 0) {
            char answer[8];
            copy_string(answer, sizeof(answer), line + 4);
            trim(answer);
            if (strlen(answer) == 1) {
                char value = (char)toupper((unsigned char)answer[0]);
                if (value >= 'A' && value <= 'D') {
                    current.answer = value;
                    flags[5] = 1;
                }
            }
        }
    }
    if (flags[0] && flags[1] && flags[2] && flags[3] &&
        flags[4] && flags[5] && count < MAX_QUESTIONS)
        questions[count++] = current;
    fclose(file);
    return count;
}

static void shuffle_questions(void)
{
    int i;
    for (i = 0; i < question_count; ++i)
        question_order[i] = i;
    for (i = question_count - 1; i > 0; --i) {
        int j = rand() % (i + 1);
        int temp = question_order[i];
        question_order[i] = question_order[j];
        question_order[j] = temp;
    }
}

static void add_seconds(char *output, size_t capacity)
{
    time_t now = time(NULL);
    struct tm *local = localtime(&now);
    if (local)
        strftime(output, capacity, "%Y-%m-%d %H:%M:%S", local);
    else
        copy_string(output, capacity, "unknown");
}

static int save_score(void)
{
    FILE *file = fopen(SCORE_FILE, "ab");
    char timestamp[32];
    if (!file)
        return 0;
    add_seconds(timestamp, sizeof(timestamp));
    fprintf(file, "%s | %s | %d分 | 答对%d/%d题\n",
            timestamp, player_name, score, correct_count, QUIZ_COUNT);
    if (fclose(file) != 0)
        return 0;
    return 1;
}

static int same_name(const char *a, const char *b)
{
    while (*a && *b) {
        unsigned char ca = (unsigned char)*a++;
        unsigned char cb = (unsigned char)*b++;
        if (ca < 128)
            ca = (unsigned char)tolower(ca);
        if (cb < 128)
            cb = (unsigned char)tolower(cb);
        if (ca != cb)
            return 0;
    }
    return *a == '\0' && *b == '\0';
}

static void load_history(const char *filter)
{
    FILE *file = fopen(SCORE_FILE, "rb");
    char line[512];
    int total_score = 0;
    history_count = 0;
    history_best = 0;
    history_average = 0;
    if (!file)
        return;

    while (fgets(line, sizeof(line), file)) {
        ScoreRecord record;
        char date[64];
        char name[128];
        int score_value;
        int correct_value;
        int total_value;
        if (sscanf(line, "%63[^|] | %127[^|] | %d分 | 答对%d/%d题",
                   date, name, &score_value, &correct_value, &total_value) != 5)
            continue;
        trim(date);
        trim(name);
        if (filter && filter[0] && !same_name(name, filter))
            continue;
        copy_string(record.time, sizeof(record.time), date);
        copy_string(record.name, sizeof(record.name), name);
        record.score = score_value;
        record.correct = correct_value;
        record.total = total_value;
        if (history_count == MAX_SCORE_RECORDS) {
            memmove(history_records, history_records + 1,
                    (MAX_SCORE_RECORDS - 1) * sizeof(history_records[0]));
            --history_count;
        }
        history_records[history_count++] = record;
        total_score += score_value;
        if (score_value > history_best)
            history_best = score_value;
    }
    fclose(file);
    if (history_count)
        history_average = total_score / history_count;
}

static RECT make_rect(int left, int top, int right, int bottom)
{
    RECT rect;
    rect.left = left;
    rect.top = top;
    rect.right = right;
    rect.bottom = bottom;
    return rect;
}

static void set_hit(HitArea *hit, RECT rect)
{
    hit->rect = rect;
    hit->valid = 1;
}

static int inside(RECT rect, POINT point)
{
    return point.x >= rect.left && point.x < rect.right &&
           point.y >= rect.top && point.y < rect.bottom;
}

static void rounded_box(HDC dc, RECT rect, COLORREF fill, COLORREF border, int radius)
{
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ old_brush = SelectObject(dc, brush);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, radius, radius);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
    DeleteObject(brush);
}

static void text(HDC dc, const char *value, RECT rect, HFONT font,
                 COLORREF color, UINT flags)
{
    wchar_t wide[1024];
    HGDIOBJ old_font;
    to_wide(value, wide, (int)(sizeof(wide) / sizeof(wide[0])));
    old_font = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, wide, -1, &rect, flags | DT_NOPREFIX);
    SelectObject(dc, old_font);
}

static void button(HDC dc, RECT rect, const char *label, int primary, int hover)
{
    COLORREF fill = primary ? (hover ? color_green_dark : color_green) :
                    (hover ? RGB(226, 239, 231) : color_pale);
    COLORREF foreground = primary ? color_white : color_green_dark;
    rounded_box(dc, rect, fill, fill, 11);
    text(dc, label, rect, font_body, foreground,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void draw_brand(HDC dc)
{
    RECT logo = make_rect(52, 28, 94, 70);
    RECT letter = make_rect(logo.left, logo.top + 1, logo.right, logo.bottom);
    rounded_box(dc, logo, color_green, color_green, 12);
    text(dc, "E", letter, font_heading, color_white,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, "环保知识竞赛", make_rect(108, 30, 360, 69),
         font_heading, color_ink, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    text(dc, "GREEN QUIZ", make_rect(110, 68, 230, 86),
         font_small, color_muted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

static void draw_home(HDC dc, int width)
{
    int card_left = 52;
    int card_right = width - 52;
    RECT hero = make_rect(card_left, 112, card_right, 332);
    RECT form = make_rect(card_left, 352, card_right, 540);
    RECT badge;

    rounded_box(dc, hero, RGB(231, 241, 234), RGB(231, 241, 234), 20);
    text(dc, "每日环保挑战", make_rect(88, 146, card_right - 30, 174),
         font_small, color_green_dark, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    text(dc, "从十道题开始，\n了解更多环保知识。",
         make_rect(88, 180, card_right - 34, 274),
         font_title, color_ink, DT_LEFT | DT_VCENTER | DT_WORDBREAK);
    text(dc, "随机抽取 10 题 · 每题 10 分 · 答完即时反馈",
         make_rect(90, 282, card_right - 40, 310),
         font_body, color_muted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    badge = make_rect(card_right - 168, 146, card_right - 92, 222);
    rounded_box(dc, badge, color_white, color_white, 18);
    text(dc, "10", make_rect(badge.left, badge.top + 5, badge.right, badge.bottom - 24),
         font_title, color_green, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, "题", make_rect(badge.left, badge.bottom - 27, badge.right, badge.bottom - 8),
         font_small, color_muted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    rounded_box(dc, form, color_white, color_line, 18);
    text(dc, "准备好了吗？", make_rect(84, 374, card_right - 32, 408),
         font_heading, color_ink, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    text(dc, "填写姓名，开始本次挑战。", make_rect(84, 408, card_right - 32, 434),
         font_small, color_muted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    set_hit(&hit_start, make_rect(card_right - 224, 466, card_right - 72, 512));
    set_hit(&hit_history, make_rect(card_right - 386, 466, card_right - 240, 512));
    button(dc, hit_start.rect, "开始答题  →", 1, hovered_button == BUTTON_START);
    button(dc, hit_history.rect, "查看成绩", 0, hovered_button == BUTTON_HISTORY);
    text(dc, "成绩保存在本机，可随时查看历史记录。",
         make_rect(84, 436, card_right - 410, 460),
         font_small, color_muted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    RECT footer = make_rect(52, 562, card_right, 596);
    text(dc, "保护环境，从了解开始。", footer, font_small, color_muted,
         DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

static void draw_quiz(HDC dc, int width)
{
    int card_left = 52;
    int card_right = width - 52;
    int content_width = card_right - card_left;
    RECT progress_card = make_rect(card_left, 108, card_right, 174);
    RECT question_card = make_rect(card_left, 194, card_right, 382);
    RECT options_card;
    RECT current_bar;
    char label[128];
    const Question *q;
    int i;
    int gap = 14;
    int col_width = (content_width - gap) / 2;
    int option_top = 398;

    if (quiz_index >= QUIZ_COUNT)
        return;
    q = &questions[question_order[quiz_index]];

    rounded_box(dc, progress_card, color_white, color_line, 16);
    snprintf(label, sizeof(label), "第 %d 题，共 %d 题", quiz_index + 1, QUIZ_COUNT);
    text(dc, label, make_rect(card_left + 24, 119, card_left + 250, 148),
         font_body, color_ink, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    snprintf(label, sizeof(label), "%d 分", score);
    text(dc, label, make_rect(card_right - 130, 119, card_right - 24, 148),
         font_body, color_green_dark, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    rounded_box(dc, make_rect(card_left + 24, 151, card_right - 24, 158),
                color_pale, color_pale, 4);
    current_bar = make_rect(card_left + 24, 151,
                            card_left + 24 + (content_width - 48) * (quiz_index + 1) / QUIZ_COUNT,
                            158);
    rounded_box(dc, current_bar, color_green, color_green, 4);

    rounded_box(dc, question_card, color_white, color_line, 16);
    snprintf(label, sizeof(label), "问题 %02d", quiz_index + 1);
    text(dc, label, make_rect(card_left + 26, 210, card_right - 24, 238),
         font_small, color_green_dark, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    text(dc, q->text, make_rect(card_left + 26, 244, card_right - 28, 356),
         font_heading, color_ink, DT_LEFT | DT_VCENTER | DT_WORDBREAK);

    for (i = 0; i < 4; ++i) {
        int col = i % 2;
        int row = i / 2;
        RECT rect = make_rect(card_left + col * (col_width + gap),
                              option_top + row * 82,
                              card_left + col * (col_width + gap) + col_width,
                              option_top + row * 82 + 68);
        COLORREF fill = color_white;
        COLORREF border = color_line;
        char option_text[MAX_OPT_LEN + 8];
        char key[2] = {(char)('A' + i), '\0'};

        if (quiz_answered && q->answer == (char)('A' + i)) {
            fill = RGB(235, 246, 239);
            border = RGB(128, 181, 151);
        } else if (quiz_answered && selected_answer == i) {
            fill = RGB(253, 241, 238);
            border = RGB(219, 161, 151);
        } else if (hovered_option == i && !quiz_answered) {
            fill = RGB(246, 250, 247);
            border = RGB(156, 191, 169);
        }
        set_hit(&hit_options[i], rect);
        rounded_box(dc, rect, fill, border, 12);

        RECT key_rect = make_rect(rect.left + 14, rect.top + 15, rect.left + 48, rect.top + 49);
        rounded_box(dc, key_rect, color_pale, color_pale, 10);
        text(dc, key, key_rect, font_body, color_green_dark,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        copy_string(option_text, sizeof(option_text), q->options[i]);
        text(dc, option_text,
             make_rect(rect.left + 60, rect.top + 8, rect.right - 14, rect.bottom - 8),
             font_body, color_ink, DT_LEFT | DT_VCENTER | DT_WORDBREAK);
    }

    options_card = make_rect(card_left, option_top, card_right, option_top + 150);
    (void)options_card;
    if (quiz_answered) {
        RECT feedback = make_rect(card_left + 2, 578, card_right - 176, 612);
        if (selected_answer == q->answer - 'A') {
            snprintf(label, sizeof(label), "回答正确！ +%d 分", SCORE_PER_Q);
            text(dc, label, feedback, font_body, color_green_dark,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        } else {
            snprintf(label, sizeof(label), "正确答案：%c  %s",
                     q->answer, q->options[q->answer - 'A']);
            text(dc, label, feedback, font_small, color_red,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
        set_hit(&hit_next, make_rect(card_right - 160, 574, card_right, 620));
        button(dc, hit_next.rect,
               quiz_index == QUIZ_COUNT - 1 ? "查看成绩  →" : "下一题  →",
               1, hovered_button == BUTTON_NEXT);
    } else {
        text(dc, "选择一个答案后即可查看反馈。",
             make_rect(card_left + 2, 578, card_right - 2, 612),
             font_small, color_muted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        hit_next.valid = 0;
    }
}

static void draw_result(HDC dc, int width, int height)
{
    RECT card;
    RECT icon;
    RECT button_rect;
    RECT second_button;
    char label[160];
    int left = (width - 540) / 2;
    int top = (height - 476) / 2;
    if (left < 30) left = 30;
    if (top < 20) top = 20;
    card = make_rect(left, top, left + 540, top + 476);
    rounded_box(dc, card, color_white, color_line, 22);

    icon = make_rect(left + 235, top + 28, left + 305, top + 98);
    rounded_box(dc, icon, color_green, color_green, 35);
    text(dc, score >= 60 ? "✓" : "!", icon, font_heading, color_white,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, "答题完成", make_rect(left + 36, top + 112, left + 504, top + 140),
         font_small, color_green_dark, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, "本次成绩", make_rect(left + 36, top + 145, left + 504, top + 184),
         font_heading, color_ink, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    snprintf(label, sizeof(label), "%d", score);
    text(dc, label, make_rect(left + 50, top + 186, left + 490, top + 278),
         font_title, color_green_dark, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, "/ 100 分", make_rect(left + 50, top + 270, left + 490, top + 300),
         font_body, color_muted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    snprintf(label, sizeof(label), "%s  ·  答对 %d 题，答错 %d 题",
             player_name, correct_count, QUIZ_COUNT - correct_count);
    text(dc, label, make_rect(left + 28, top + 306, left + 512, top + 338),
         font_body, color_ink, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (score >= 90)
        copy_string(label, sizeof(label), "环保达人！知识非常扎实");
    else if (score >= 80)
        copy_string(label, sizeof(label), "成绩优秀，环保知识掌握得很好");
    else if (score >= 60)
        copy_string(label, sizeof(label), "顺利过关，继续加油");
    else
        copy_string(label, sizeof(label), "继续积累知识，一起守护地球");
    text(dc, label, make_rect(left + 28, top + 346, left + 512, top + 378),
         font_small, color_green_dark, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    button_rect = make_rect(left + 44, top + 404, left + 252, top + 450);
    second_button = make_rect(left + 268, top + 404, left + 496, top + 450);
    set_hit(&hit_my_scores, button_rect);
    set_hit(&hit_again, second_button);
    button(dc, button_rect, "查看我的成绩", 0, hovered_button == BUTTON_MY_SCORES);
    button(dc, second_button, "再答一次  →", 1, hovered_button == BUTTON_AGAIN);
}

static void draw_history(HDC dc, int width)
{
    int left = 52;
    int right = width - 52;
    int i;
    int visible_count;
    char label[160];
    RECT card = make_rect(left, 128, right, 220);
    RECT list_card = make_rect(left, 230, right, 630);
    RECT search_button = make_rect(right - 146, 160, right - 24, 204);

    text(dc, "历史成绩", make_rect(left, 108, right, 142),
         font_heading, color_ink, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    text(dc, "按姓名查看个人答题记录", make_rect(left + 3, 142, right, 164),
         font_small, color_muted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    rounded_box(dc, card, color_white, color_line, 16);
    text(dc, "参赛者姓名", make_rect(left + 22, 138, left + 190, 159),
         font_small, color_muted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    set_hit(&hit_search, search_button);
    button(dc, search_button, "查询", 1, hovered_button == BUTTON_SEARCH);

    if (history_name[0] && history_count > 0) {
        snprintf(label, sizeof(label), "共 %d 次   ·   最高 %d 分   ·   平均 %d 分",
                 history_count, history_best, history_average);
        text(dc, label, make_rect(left + 22, 236, right - 170, 258),
             font_small, color_green_dark, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    rounded_box(dc, list_card, color_white, color_line, 16);
    text(dc, "答题时间", make_rect(left + 22, 264, left + 310, 286),
         font_small, color_muted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    text(dc, "答对题数", make_rect(right - 250, 264, right - 142, 286),
         font_small, color_muted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    text(dc, "得分", make_rect(right - 130, 264, right - 24, 286),
         font_small, color_muted, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    rounded_box(dc, make_rect(left + 20, 290, right - 20, 291),
                color_line, color_line, 1);

    if (!history_name[0]) {
        text(dc, "输入姓名，查看自己的成绩。",
             make_rect(left + 30, 298, right - 30, 364),
             font_body, color_muted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }
    if (history_count == 0) {
        snprintf(label, sizeof(label), "没有找到“%s”的成绩记录。", history_name);
        text(dc, label, make_rect(left + 30, 298, right - 30, 364),
             font_body, color_muted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }

    visible_count = history_count < 7 ? history_count : 7;
    for (i = 0; i < visible_count; ++i) {
        ScoreRecord *record = &history_records[history_count - 1 - i];
        int y = 296 + i * 43;
        RECT row = make_rect(left + 18, y, right - 18, y + 42);
        if ((i % 2) == 0)
            rounded_box(dc, row, RGB(249, 251, 249), RGB(249, 251, 249), 7);
        text(dc, record->time, make_rect(left + 28, y + 2, left + 320, y + 40),
             font_small, color_ink, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        snprintf(label, sizeof(label), "%d / %d", record->correct, record->total);
        text(dc, label, make_rect(right - 250, y + 2, right - 142, y + 40),
             font_small, color_muted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        snprintf(label, sizeof(label), "%d 分", record->score);
        text(dc, label, make_rect(right - 130, y + 2, right - 30, y + 40),
             font_body, color_green_dark, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    if (history_count > visible_count) {
        snprintf(label, sizeof(label), "仅显示最近 %d 条记录", visible_count);
        text(dc, label, make_rect(left + 22, 602, right - 24, 622),
             font_small, color_muted, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
}

static void layout_edits(void)
{
    RECT client;
    int width;
    if (!main_window)
        return;
    GetClientRect(main_window, &client);
    width = client.right;
    if (player_edit) {
        ShowWindow(player_edit, current_view == VIEW_HOME ? SW_SHOW : SW_HIDE);
        MoveWindow(player_edit, 84, 466, width - 84 - 52 - 410, 46, TRUE);
    }
    if (history_edit) {
        ShowWindow(history_edit, current_view == VIEW_HISTORY ? SW_SHOW : SW_HIDE);
        MoveWindow(history_edit, 74, 160, width - 52 - 146 - 74, 42, TRUE);
    }
}

static void paint_window(HWND window)
{
    PAINTSTRUCT paint;
    HDC dc = BeginPaint(window, &paint);
    RECT client;
    int width;
    int height;

    GetClientRect(window, &client);
    width = client.right;
    height = client.bottom;
    FillRect(dc, &client, brush_background);
    SetBkMode(dc, TRANSPARENT);

    if (current_view != VIEW_RESULT) {
        RECT header = make_rect(32, 18, width - 32, 96);
        rounded_box(dc, header, color_white, color_line, 16);
        draw_brand(dc);
    } else {
        RECT header = make_rect(32, 18, width - 32, 96);
        rounded_box(dc, header, color_white, color_line, 16);
        draw_brand(dc);
    }

    hit_start.valid = hit_history.valid = hit_home.valid = 0;
    hit_search.valid = hit_again.valid = hit_my_scores.valid = hit_next.valid = 0;
    for (int i = 0; i < 4; ++i)
        hit_options[i].valid = 0;

    switch (current_view) {
    case VIEW_HOME:
        draw_home(dc, width);
        break;
    case VIEW_QUIZ:
        draw_quiz(dc, width);
        break;
    case VIEW_RESULT:
        draw_result(dc, width, height);
        break;
    case VIEW_HISTORY:
        draw_history(dc, width);
        set_hit(&hit_home, make_rect(width - 180, 40, width - 58, 78));
        button(dc, hit_home.rect, "返回首页", 0, hovered_button == BUTTON_HOME);
        break;
    }
    EndPaint(window, &paint);
}

static void begin_quiz(void)
{
    wchar_t wide_name[64];
    GetWindowTextW(player_edit, wide_name, 64);
    from_wide(wide_name, player_name, (int)sizeof(player_name));
    trim(player_name);
    if (!player_name[0])
        copy_string(player_name, sizeof(player_name), "匿名选手");
    if (question_count < QUIZ_COUNT) {
        MessageBoxW(main_window, L"题库不足 10 道题，请检查 questions.txt。",
                    L"暂时无法开始", MB_OK | MB_ICONWARNING);
        return;
    }
    shuffle_questions();
    quiz_index = 0;
    score = 0;
    correct_count = 0;
    quiz_answered = 0;
    selected_answer = -1;
    current_view = VIEW_QUIZ;
    layout_edits();
    InvalidateRect(main_window, NULL, TRUE);
}

static void finish_quiz(void)
{
    if (!save_score()) {
        MessageBoxW(main_window, L"成绩没有成功保存，请检查目录写入权限。",
                    L"保存失败", MB_OK | MB_ICONWARNING);
    }
    current_view = VIEW_RESULT;
    InvalidateRect(main_window, NULL, TRUE);
}

static void answer_question(int index)
{
    const Question *q;
    if (current_view != VIEW_QUIZ || quiz_answered ||
        index < 0 || index > 3)
        return;
    q = &questions[question_order[quiz_index]];
    selected_answer = index;
    quiz_answered = 1;
    if (q->answer == (char)('A' + index)) {
        score += SCORE_PER_Q;
        ++correct_count;
    }
    InvalidateRect(main_window, NULL, TRUE);
}

static void next_question(void)
{
    if (!quiz_answered)
        return;
    if (quiz_index == QUIZ_COUNT - 1) {
        finish_quiz();
        return;
    }
    ++quiz_index;
    quiz_answered = 0;
    selected_answer = -1;
    InvalidateRect(main_window, NULL, TRUE);
}

static void search_history(void)
{
    wchar_t wide_name[64];
    GetWindowTextW(history_edit, wide_name, 64);
    from_wide(wide_name, history_name, (int)sizeof(history_name));
    trim(history_name);
    load_history(history_name);
    InvalidateRect(main_window, NULL, TRUE);
}

static int hit_button(POINT point, HitArea *area)
{
    return area->valid && inside(area->rect, point);
}

static LRESULT CALLBACK window_proc(HWND window, UINT message,
                                    WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_CREATE: {
        font_title = CreateFontW(34, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        font_heading = CreateFontW(23, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                   CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        font_body = CreateFontW(17, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        font_small = CreateFontW(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        brush_background = CreateSolidBrush(color_bg);
        brush_edit = CreateSolidBrush(color_white);

        player_edit = CreateWindowExW(0, L"EDIT", L"",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                      84, 466, 400, 46, window,
                                      (HMENU)(INT_PTR)IDC_PLAYER_NAME,
                                      ((LPCREATESTRUCT)lparam)->hInstance, NULL);
        history_edit = CreateWindowExW(0, L"EDIT", L"",
                                       WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL,
                                       74, 140, 400, 42, window,
                                       (HMENU)(INT_PTR)IDC_HISTORY_NAME,
                                       ((LPCREATESTRUCT)lparam)->hInstance, NULL);
        if (!font_title || !font_heading || !font_body || !font_small ||
            !player_edit || !history_edit)
            return -1;
        SendMessageW(player_edit, WM_SETFONT, (WPARAM)font_body, TRUE);
        SendMessageW(history_edit, WM_SETFONT, (WPARAM)font_body, TRUE);
        SendMessageW(player_edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                     MAKELPARAM(12, 12));
        SendMessageW(history_edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                     MAKELPARAM(12, 12));
        layout_edits();
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paint_window(window);
        return 0;
    case WM_SIZE:
        layout_edits();
        InvalidateRect(window, NULL, TRUE);
        return 0;
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wparam, color_ink);
        SetBkColor((HDC)wparam, color_white);
        return (LRESULT)brush_edit;
    case WM_MOUSEMOVE: {
        POINT point = {GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
        int old_option = hovered_option;
        int old_button = hovered_button;
        hovered_option = -1;
        hovered_button = 0;
        if (current_view == VIEW_QUIZ && !quiz_answered) {
            for (int i = 0; i < 4; ++i)
                if (hit_button(point, &hit_options[i]))
                    hovered_option = i;
        }
        if (current_view == VIEW_HOME) {
            if (hit_button(point, &hit_start)) hovered_button = BUTTON_START;
            else if (hit_button(point, &hit_history)) hovered_button = BUTTON_HISTORY;
        } else if (current_view == VIEW_QUIZ && quiz_answered &&
                   hit_button(point, &hit_next)) {
            hovered_button = BUTTON_NEXT;
        } else if (current_view == VIEW_RESULT) {
            if (hit_button(point, &hit_my_scores)) hovered_button = BUTTON_MY_SCORES;
            else if (hit_button(point, &hit_again)) hovered_button = BUTTON_AGAIN;
        } else if (current_view == VIEW_HISTORY) {
            if (hit_button(point, &hit_home)) hovered_button = BUTTON_HOME;
            else if (hit_button(point, &hit_search)) hovered_button = BUTTON_SEARCH;
        }
        if (old_option != hovered_option || old_button != hovered_button)
            InvalidateRect(window, NULL, FALSE);
        TRACKMOUSEEVENT tracking = {sizeof(tracking), TME_LEAVE, window, 0};
        TrackMouseEvent(&tracking);
        return 0;
    }
    case WM_MOUSELEAVE:
        hovered_option = -1;
        hovered_button = 0;
        InvalidateRect(window, NULL, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        POINT point = {GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
        SetFocus(window);
        if (current_view == VIEW_HOME) {
            if (hit_button(point, &hit_start))
                begin_quiz();
            else if (hit_button(point, &hit_history)) {
                current_view = VIEW_HISTORY;
                if (!history_name[0])
                    copy_string(history_name, sizeof(history_name), player_name);
                if (history_name[0]) {
                    wchar_t wide[64];
                    to_wide(history_name, wide, 64);
                    SetWindowTextW(history_edit, wide);
                }
                search_history();
                layout_edits();
                InvalidateRect(window, NULL, TRUE);
            } else if (PtInRect(&(RECT){84, 466, 84 + 400, 512}, point)) {
                SetFocus(player_edit);
            }
        } else if (current_view == VIEW_QUIZ) {
            if (!quiz_answered) {
                for (int i = 0; i < 4; ++i)
                    if (hit_button(point, &hit_options[i])) {
                        answer_question(i);
                        break;
                    }
            } else if (hit_button(point, &hit_next)) {
                next_question();
            }
        } else if (current_view == VIEW_RESULT) {
            if (hit_button(point, &hit_my_scores)) {
                current_view = VIEW_HISTORY;
                copy_string(history_name, sizeof(history_name), player_name);
                load_history(history_name);
                wchar_t wide[64];
                to_wide(history_name, wide, 64);
                SetWindowTextW(history_edit, wide);
                layout_edits();
                InvalidateRect(window, NULL, TRUE);
            } else if (hit_button(point, &hit_again)) {
                current_view = VIEW_HOME;
                layout_edits();
                InvalidateRect(window, NULL, TRUE);
            }
        } else if (current_view == VIEW_HISTORY) {
            if (hit_button(point, &hit_home)) {
                current_view = VIEW_HOME;
                layout_edits();
                InvalidateRect(window, NULL, TRUE);
            } else if (hit_button(point, &hit_search)) {
                search_history();
            } else if (PtInRect(&(RECT){74, 160, 74 + 450, 202}, point)) {
                SetFocus(history_edit);
            }
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wparam == VK_RETURN) {
            if (current_view == VIEW_HOME)
                begin_quiz();
            else if (current_view == VIEW_QUIZ && quiz_answered)
                next_question();
            else if (current_view == VIEW_HISTORY)
                search_history();
        } else if (wparam == VK_ESCAPE && current_view != VIEW_HOME) {
            current_view = VIEW_HOME;
            layout_edits();
            InvalidateRect(window, NULL, TRUE);
        } else if (current_view == VIEW_QUIZ && !quiz_answered) {
            if (wparam >= 'A' && wparam <= 'D')
                answer_question((int)(wparam - 'A'));
            else if (wparam >= '1' && wparam <= '4')
                answer_question((int)(wparam - '1'));
        }
        return 0;
    case WM_COMMAND:
        if (LOWORD(wparam) == IDC_HISTORY_NAME && HIWORD(wparam) == EN_CHANGE) {
            wchar_t wide[64];
            GetWindowTextW(history_edit, wide, 64);
            from_wide(wide, history_name, (int)sizeof(history_name));
        }
        return 0;
    case WM_DESTROY:
        if (font_title) DeleteObject(font_title);
        if (font_heading) DeleteObject(font_heading);
        if (font_body) DeleteObject(font_body);
        if (font_small) DeleteObject(font_small);
        if (brush_background) DeleteObject(brush_background);
        if (brush_edit) DeleteObject(brush_edit);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static void set_application_directory(void)
{
    wchar_t path[MAX_PATH];
    wchar_t *slash;
    DWORD length = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
        return;
    slash = wcsrchr(path, L'\\');
    if (slash) {
        *slash = L'\0';
        SetCurrentDirectoryW(path);
    }
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous,
                   LPSTR command_line, int show_command)
{
    WNDCLASSEXW window_class;
    RECT window_rect = {0, 0, 1000, 700};
    MSG message;
    (void)previous;
    (void)command_line;

    set_application_directory();
    question_count = load_questions();
    if (question_count == 0) {
        MessageBoxW(NULL, L"无法读取 questions.txt，或题库中没有有效题目。",
                    L"题库错误", MB_OK | MB_ICONERROR);
        return 1;
    }
    srand((unsigned int)(time(NULL) ^ GetTickCount()));

    memset(&window_class, 0, sizeof(window_class));
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(NULL, IDC_ARROW);
    window_class.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    window_class.lpszClassName = L"EcoQuizNativeWindow";
    if (!RegisterClassExW(&window_class)) {
        MessageBoxW(NULL, L"窗口注册失败。", L"启动失败", MB_OK | MB_ICONERROR);
        return 1;
    }

    AdjustWindowRect(&window_rect,
                     WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                     FALSE);
    main_window = CreateWindowExW(
        0, window_class.lpszClassName, L"环保知识竞赛",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT,
        window_rect.right - window_rect.left,
        window_rect.bottom - window_rect.top,
        NULL, NULL, instance, NULL);
    if (!main_window) {
        MessageBoxW(NULL, L"窗口创建失败。", L"启动失败", MB_OK | MB_ICONERROR);
        return 1;
    }

    layout_edits();
    ShowWindow(main_window, show_command);
    UpdateWindow(main_window);
    while (GetMessageW(&message, NULL, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return (int)message.wParam;
}
