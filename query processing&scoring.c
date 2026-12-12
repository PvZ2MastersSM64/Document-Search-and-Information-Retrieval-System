#include <stdio.h>
#include <string.h>
#include <ctype.h>

#define MAX_WORDS 20
#define MAX_LEN   50
#define MAX_DOCS  10

// =========================================================================
// PLACEHOLDER STRUCTS (Mirrors Inverted Index teammate's linked list)
// =========================================================================
typedef struct Posting {
    int doc_id;
    int freq;              // how many times the word appears in this doc
    struct Posting *next;  // pointer to next document
} Posting;

typedef struct {
    char word[MAX_LEN];
    Posting *head;
} IndexEntry;

// =========================================================================
// QUERY & RESULT STRUCTS
// =========================================================================
typedef struct {
    char words[MAX_WORDS][MAX_LEN];
    int count;
} Query;

typedef struct {
    int doc_id;
    int score;
} SearchResult;

// =========================================================================
// 3 CORE FUNCTIONS
// =========================================================================

// 1. Lowercase query and split it into clean words
void parse_query(const char *input, Query *q) {
    q->count = 0;
    int len = 0;

    for (int i = 0; ; i++) {
        char c = input[i];
        if (isalnum((unsigned char)c)) {
            q->words[q->count][len++] = (char)tolower((unsigned char)c);
        } else {
            if (len > 0) {
                q->words[q->count][len] = '\0'; // end current word
                q->count++;
                len = 0;
            }
            if (c == '\0') break; // end of entire search string
        }
    }
}

// 2. Look up each word in the index, add up scores, and sort highest first
int search_and_score(IndexEntry index[], int index_size, Query *q, SearchResult results[]) {
    int doc_scores[MAX_DOCS] = {0}; // Tracks score for each doc_id

    // Loop through every word the user searched for
    for (int i = 0; i < q->count; i++) {
        // Find the word in the index
        for (int j = 0; j < index_size; j++) {
            if (strcmp(q->words[i], index[j].word) == 0) {
                // Walk the linked list of documents containing this word
                Posting *curr = index[j].head;
                while (curr != NULL) {
                    doc_scores[curr->doc_id] += curr->freq;
                    curr = curr->next;
                }
            }
        }
    }

    // Put all documents with any score into the results array
    int match_count = 0;
    for (int d = 0; d < MAX_DOCS; d++) {
        if (doc_scores[d] > 0) {
            results[match_count].doc_id = d;
            results[match_count].score = doc_scores[d];
            match_count++;
        }
    }

    // rank highest score first
    for (int i = 0; i < match_count - 1; i++) {
        for (int j = 0; j < match_count - i - 1; j++) {
            if (results[j].score < results[j + 1].score) {
                SearchResult temp = results[j];
                results[j] = results[j + 1];
                results[j + 1] = temp;
            }
        }
    }

    return match_count;
}

// 3. Print ranked results
void print_results(const char filenames[][MAX_LEN], SearchResult results[], int count) {
    if (count == 0) {
        printf("No matching documents found.\n");
        return;
    }
    for (int i = 0; i < count; i++) {
        int id = results[i].doc_id;
        printf("Rank %d: %s (Score: %d)\n", i + 1, filenames[id], results[i].score);
    }
}

// =========================================================================
// TESTING
// =========================================================================
int main(void) {
    char filenames[3][MAX_LEN] = {"doc1.txt", "doc2.txt", "doc3.txt"};

    // Fake linked lists for "mario" and "level"
    Posting p1 = {0, 2, NULL};  // doc1 has "mario" 2 times
    Posting p2 = {1, 5, &p1};   // doc2 has "mario" 5 times
    Posting p3 = {1, 1, NULL};  // doc2 has "level" 1 time
    Posting p4 = {2, 3, &p3};   // doc3 has "level" 3 times

    IndexEntry fake_index[2] = {
        {"mario", &p2},
        {"level", &p4}
    };

    char user_query[] = "Mario Level!";
    Query q;
    SearchResult results[MAX_DOCS];

    printf("Query: \"%s\"\n\n", user_query);
    parse_query(user_query, &q);
    int matches = search_and_score(fake_index, 2, &q, results);
    print_results(filenames, results, matches);

    return 0;
}