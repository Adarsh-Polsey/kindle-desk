#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

// The books folder, as the Mac's console sees it. A name is "Book.epub" or "Folder/Book.epub";
// anything that would lead out of the folder, or is not something to read, is refused.
//
//   Mac     file <tab> name <tab> bytes in all <tab> offset, then a line of base64
//   Kindle  filegot <tab> name <tab> next offset     (all of them: it is saved)
//   Kindle  filebad <tab> name <tab> why
//   Kindle  files, then for each: name <tab> bytes <tab> time

void files_open(const char *dir);

// Says whether the last piece came, and there is a new book.
bool files_take(const char *text, void (*say)(const char *what));

void files_list(void (*say)(const char *what));

// Also removes KOReader's notes about the book.
bool files_remove(const char *name);

// The whole path of a file that is there.
bool files_path(const char *name, char *out, size_t size);

int files_free_mb(void);

typedef struct {
    char name[200];
    time_t added, read; // 0: never opened
    int percent;        // how far it was read
    char author[80];    // from the book itself, once it was opened
} book_t;

#define BOOK_READ 98 // percent: the last pages are seldom turned

// Those being read, the last one first; then new ones, the newest first; then those that were read.
int files_books(book_t *out, int most);
