#include <stdio.h>
#include <string.h>

#define MAX_TERMS 100
#define MAX_DOCS 50
#define MAX_WORD_LEN 50

typedef struct {
    int docID;
    int frequency;
} Posting;

typedef struct {
    char word[MAX_WORD_LEN];
    Posting postings[MAX_DOCS];
    int posting_count;
} TermEntry;

TermEntry index_table[MAX_TERMS];
int term_count = 0;

void add_posting(const char word[], int docID) {
    int found_term_index = -1;

    for (int i = 0; i < term_count; i++) {
        if (strcmp(index_table[i].word, word) == 0) {
            found_term_index = i;
            break;
        }
    }

    if (found_term_index == -1) {
        if (term_count >= MAX_TERMS) {
            printf("Index is full!\n");
            return;
        }
        found_term_index = term_count;
        strcpy(index_table[found_term_index].word, word);
        index_table[found_term_index].posting_count = 0;
        term_count++;
    }

    TermEntry *term = &index_table[found_term_index];
    for (int j = 0; j < term->posting_count; j++) {
        if (term->postings[j].docID == docID) {
            term->postings[j].frequency++;
            return;
        }
    }

    if (term->posting_count >= MAX_DOCS) {
        printf("Too many docs for word '%s'!\n", word);
        return;
    }

    int pos = term->posting_count;
    term->postings[pos].docID = docID;
    term->postings[pos].frequency = 1;
    term->posting_count++;
}

void print_index(void) {
    printf("\n=== Simple Index ===\n");
    if (term_count == 0) {
        printf("(empty)\n");
        return;
    }

    for (int i = 0; i < term_count; i++) {
        printf("Term: %s\n  -> ", index_table[i].word);
        for (int j = 0; j < index_table[i].posting_count; j++) {
            printf("Doc %d (freq: %d)",
                   index_table[i].postings[j].docID,
                   index_table[i].postings[j].frequency);
            if (j < index_table[i].posting_count - 1) {
                printf(" -> ");
            }
        }
        printf("\n");
    }
    printf("====================\n\n");
}

int main(void) {
    add_posting("apple", 1);
    add_posting("apple", 1);
    add_posting("apple", 2);

    print_index();
    return 0;
}