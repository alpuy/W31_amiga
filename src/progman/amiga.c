/*
 * amiga.c - the Amiga's own programs in Program Manager: the groups "Amiga"
 * and "Amiga Games", made from the icons found on its disks (reading the
 * file AMIGA$ gives the list: kind, name, the icon's path; kernel/amiga.c).
 * At the first start, and with File > Find Amiga Programs.
 */
#include "progman.h"

void group_write_batch(void);
extern BOOL g_batch;                    /* group.c: files written at the end */
#define PER_GROUP 40

static BOOL add(HWND g, LPSTR name, LPSTR cmd, LPSTR icon, WORD index)
{
    itemprops ip;
    BOOL ok;
    ip.cmd = s_dup(cmd);
    ip.desc = s_dup(name);
    ip.dir = s_dup("");
    ip.iconpath = s_dup(icon);
    ip.iconindex = index;
    ip.has_pos = FALSE;
    ip.x = ip.y = 0;
    ip.hotkey = 0;
    ip.minimized = FALSE;
    ip.icon = NULL;
    ip.dde = TRUE;
    ok = ip.cmd && ip.desc && ip.dir && ip.iconpath && group_add_item(g, &ip);
    itemprops_free(&ip);
    return ok;
}

static void group_title(char *t, char kind, int n)
{
    s_cpy(t, kind == 'G' ? "Amiga Games" : "Amiga", 32);
    if (n > 1) {
        s_cat(t, " ", 32);
        s_utoa(t + s_len(t), n);
    }
}

static HWND new_group_of(char kind, int n)
{
    char t[32], f[24];
    group_title(t, kind, n);
    s_cpy(f, kind == 'G' ? "AMGAME" : "AMIGA", sizeof f);
    s_utoa(f + s_len(f), n);
    s_cat(f, ".GRP", sizeof f);
    return create_group_named(t, f);
}

void amiga_programs(HWND frame)
{
    OFSTRUCT of;
    HFILE f;
    LONG size, n = 0;
    LPSTR text = NULL, p;
    LPSTR FAR *line = NULL;
    int lines = 0, i, j, k;
    HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
    HWND g;
    char t[32];
    (void)frame;
    f = OpenFile("C:\\TEMP\\AMIGA$", &of, OF_READ);
    if (f != HFILE_ERROR) {
        size = _llseek(f, 0, 2);
        _llseek(f, 0, 0);
        text = mem_alloc(size + 1);
        while (text && n < size) {
            int r = _lread(f, text + n, size - n > 16384 ? 16384 : (WORD)(size - n));
            if (r <= 0)
                break;
            n += r;
        }
        _lclose(f);
    }
    if (text) {
        text[n] = 0;
        for (p = text; *p; p++)
            lines += *p == '\n';
        line = (LPSTR FAR *)mem_alloc((lines + 1UL) * sizeof(LPSTR));
    }
    /* the groups anew */
    for (k = 0; k < 2; k++)
        for (i = 1; i < 12; i++) {
            group_title(t, k ? 'G' : 'T', i);
            if ((g = group_find(t)) != NULL)
                delete_group(g);
        }
    g_batch = TRUE;
    if (line) {
        lines = 0;
        for (p = text; *p;) {
            LPSTR e = p;
            while (*e && *e != '\r')
                e++;
            /* by name */
            for (j = lines; j > 0 && lstrcmpi(line[j - 1] + 2, p + 2) > 0; j--)
                line[j] = line[j - 1];
            line[j] = p;
            lines++;
            if (*e)
                *e = 0, e += 2;
            p = e;
        }
        /* the names' ends */
        for (i = 0; i < lines; i++)
            for (p = line[i] + 2; *p; p++)
                if (*p == '\t') {
                    *p = 0;
                    break;
                }
    }
    for (k = 0; k < 2; k++) {
        int in = 0, made = 0;
        char kind = k ? 'T' : 'G';
        g = NULL;
        if (kind == 'T' && (g = new_group_of(kind, ++made)) != NULL) {
            add(g, "Amiga Shell", "AMISHELL.EXE", "PROGMAN.EXE", 1);
            add(g, "Boot Setup", "C:\\ARRANQUE", "PROGMAN.EXE", 10);
            add(g, "Restart Amiga", "RESTART.EXE", "PROGMAN.EXE", 38);
            in = 3;
        }
        for (i = 0; line && i < lines; i++) {
            LPSTR path = line[i] + 2;
            if (line[i][0] != kind)
                continue;
            path += s_len(path) + 1;
            if (!g || in == PER_GROUP) {
                if ((g = new_group_of(kind, ++made)) == NULL)
                    break;
                in = 0;
            }
            if (add(g, line[i] + 2, path, path, 0))
                in++;
        }
    }
    group_write_batch();
    ini_groups_changed();
    WritePrivateProfileString("Settings", "AmigaPrograms", "1", g_ini);
    mem_free((LPSTR)line);
    mem_free(text);
    SetCursor(old);
}

/* File > Amiga Icon Information: the selected item's program */
void cmd_amigaicon(HWND frame)
{
    HWND g = (HWND)(WORD)SendMessage(g_client, WM_MDIGETACTIVE, 0, 0);
    itemprops ip;
    char p[160];
    int n = 0;
    if (!g || IsIconic(g) || !group_selected_name(g) || !group_get_props(g, &ip)) {
        MessageBox(frame, "Choose a program first.", "Icon Information", MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (ip.cmd) {
        LPSTR s = ip.cmd;
        char end = ' ';
        if (*s == '"')
            end = *s++;
        while (*s && *s != end && n < (int)sizeof p - 1)
            p[n++] = *s++;
    }
    p[n] = 0;
    itemprops_free(&ip);
    amiga_icon_info(frame, g_hinst, p);
}
