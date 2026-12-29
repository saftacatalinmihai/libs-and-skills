/* backup.c: archi-server backup <data folder> <backup folder>
 *
 * Copies every model that changed since the last run. SQLite makes the copies, so they are
 * whole even while people edit. Each copy gets the model's mtime, bumped by 1 second when
 * `time(NULL) > changed + 1` so strict `st_mtime > changed` skips unchanged models. */

internal S64 model_changed_at(const char *path)
{
    char journal[PATH_SIZE + 8];
    struct stat info;
    S64 changed = stat(path, &info) == 0 ? (S64)info.st_mtime : 0;
    snprintf(journal, sizeof journal, "%s-wal", path);
    if (stat(journal, &info) == 0 && (S64)info.st_mtime > changed) changed = (S64)info.st_mtime;
    return changed;
}

internal int backup_model(const char *source, const char *target)
{
    char partial[PATH_SIZE + 16];
    sqlite3 *db = NULL;
    sqlite3_stmt *query = NULL;
    int ok;
    snprintf(partial, sizeof partial, "%s.partial", target);
    remove(partial);
    ok = sqlite3_open_v2(source, &db, SQLITE_OPEN_READWRITE, NULL) == SQLITE_OK && sqlite3_busy_timeout(db, 5000) == SQLITE_OK &&
         sqlite3_prepare_v2(db, "VACUUM INTO ?", -1, &query, NULL) == SQLITE_OK && sqlite3_bind_text(query, 1, partial, -1, SQLITE_STATIC) == SQLITE_OK &&
         sqlite3_step(query) == SQLITE_DONE;
    if (!ok) fprintf(stderr, "%s: %s\n", source, sqlite3_errmsg(db));
    sqlite3_finalize(query);
    sqlite3_close(db);
    return ok && rename(partial, target) == 0;
}

internal int backup_run(const char *from, const char *to)
{
    DIR *folder = opendir(from);
    struct dirent *entry;
    U32 total = 0, copied = 0, failed = 0;
    if (folder == NULL) { fprintf(stderr, "cannot read %s\n", from); return 1; }
    umask(077);
    if (mkdir(to, 0700) != 0 && errno != EEXIST) { fprintf(stderr, "cannot make %s\n", to); return 1; }
    while ((entry = readdir(folder)) != NULL) {
        char source[PATH_SIZE], target[PATH_SIZE];
        struct stat info;
        struct timespec times[2];
        S64 changed;
        size_t size = strlen(entry->d_name);
        if (size < 4 || strcmp(entry->d_name + size - 3, ".db") != 0) continue;
        if (snprintf(source, sizeof source, "%s/%s", from, entry->d_name) >= (int)sizeof source || snprintf(target, sizeof target, "%s/%s", to, entry->d_name) >= (int)sizeof target) continue;
        total += 1;
        changed = model_changed_at(source);
        /* Changes within the same second as the last copy: one more copy is cheap, a missed one is not. */
        if (stat(target, &info) == 0 && (S64)info.st_mtime > changed) continue;
        if (!backup_model(source, target)) { failed += 1; continue; }
        times[0].tv_sec = times[1].tv_sec = (time_t)(changed + (time(NULL) > changed + 1 ? 1 : 0));
        times[0].tv_nsec = times[1].tv_nsec = 0;
        utimensat(AT_FDCWD, target, times, 0);
        copied += 1;
    }
    closedir(folder);
    printf("%u of %u models copied, %u unchanged, %u failed\n", copied, total, total - copied - failed, failed);
    return failed != 0;
}
