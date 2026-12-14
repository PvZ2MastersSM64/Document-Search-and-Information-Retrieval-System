#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_WORD_LEN 64
#define MAX_QUERY_WORDS 20
#define TOP_K 10
#define HASH_SIZE 65536   /* hash buckets */
#define INDEX_REPS 1000   /* timing runs */
#define SCAN_REPS 10      /* timing runs */

/* Data structures */
typedef struct {
    int docID;
    char filename[256];
    char *content;      /* file text */
    long total_terms;   /* word count */
} Document;

typedef struct {
    int docID;
    int frequency;
} Posting;

typedef struct {
    char word[MAX_WORD_LEN];
    Posting *postings;  /* array of postings */
    int posting_count;
    int posting_cap;
    int next;           /* hash chain */
} TermEntry;

typedef struct {
    char words[MAX_QUERY_WORDS][MAX_WORD_LEN];
    int count;
} Query;

typedef struct {
    int docID;
    int score;
} SearchResult;

/* globals */
Document *docs = NULL;
int doc_count = 0;
int doc_cap = 0;

TermEntry *index_table = NULL;
int term_count = 0;
int term_cap = 0;

long collection_total_terms = 0;
double last_build_time_ms = -1.0;  /* -1 = not built this session */
int built_with_hash = 1;

static int hash_heads[HASH_SIZE];
int use_hash = 1;

static unsigned hash_word(const char *s) {
    unsigned h = 5381;
    while (*s) h = h * 33u + (unsigned char)*s++;
    return h % HASH_SIZE;
}

static void reset_hash(void) {
    memset(hash_heads, 0, sizeof(hash_heads));
}

static void hash_insert(int idx) {
    unsigned h = hash_word(index_table[idx].word);
    index_table[idx].next = hash_heads[h];
    hash_heads[h] = idx + 1;
}

/* print index build time */
static void print_build_time(FILE *out, const char *label) {
    if (last_build_time_ms >= 0.0)
        fprintf(out, "%s%.2f ms (%s lookup)\n", label, last_build_time_ms, built_with_hash ? "hash" : "linear");
    else
        fprintf(out, "%sN/A (not built in this session)\n", label);
}

/* read a line from stdin, drop the newline and any extra characters */
static int read_line(char *buf, size_t size) {
    if (fgets(buf, (int)size, stdin) == NULL) return 0;
    size_t len = strcspn(buf, "\r\n");
    if (buf[len] == '\0') {
        int c;
        while ((c = getchar()) != '\n' && c != EOF) {}
    }
    buf[len] = '\0';
    return 1;
}

/* Memory cleanup */
void free_index(void) {
    if (index_table != NULL) {
        for (int i = 0; i < term_count; i++) {
            free(index_table[i].postings);
        }
        free(index_table);
        index_table = NULL;
    }
    term_count = 0;
    term_cap = 0;
    last_build_time_ms = -1.0;
    reset_hash();
}

void free_documents(void) {
    if (docs != NULL) {
        for (int i = 0; i < doc_count; i++) {
            free(docs[i].content);
        }
        free(docs);
        docs = NULL;
    }
    doc_count = 0;
    doc_cap = 0;
    collection_total_terms = 0;
}

/* File loading */
static int ends_with_ignore_case(const char *str, const char *suffix) {
    size_t s_len = strlen(str);
    size_t suf_len = strlen(suffix);
    if (s_len < suf_len) return 0;
    const char *tail = str + (s_len - suf_len);
    for (size_t i = 0; i < suf_len; i++) {
        if (tolower((unsigned char)tail[i]) != tolower((unsigned char)suffix[i])) {
            return 0;
        }
    }
    return 1;
}

int load_single_file(const char *filepath) {
    /* skip these files */
    if (ends_with_ignore_case(filepath, "filelist.txt") ||
        ends_with_ignore_case(filepath, "readme.txt")) {
        printf("Skipping non-article file: %s\n", filepath);
        return 0;
    }

    /* skip duplicates */
    for (int i = 0; i < doc_count; i++) {
        if (strcmp(docs[i].filename, filepath) == 0) {
            printf("Skipping duplicate file: %s\n", filepath);
            return 0;
        }
    }

    FILE *fp = fopen(filepath, "rb");
    if (fp == NULL) {
        printf("Warning: Could not open '%s' (skipping).\n", filepath);
        return 0;
    }

    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    rewind(fp);

    if (fsize <= 0) {
        printf("Warning: '%s' is empty (skipping).\n", filepath);
        fclose(fp);
        return 0;
    }

    char *buf = (char *)malloc((size_t)fsize + 1);
    if (buf == NULL) {
        printf("Error: Out of memory reading '%s'.\n", filepath);
        fclose(fp);
        return 0;
    }

    size_t read_bytes = fread(buf, 1, (size_t)fsize, fp);
    buf[read_bytes] = '\0';
    fclose(fp);

    if (doc_count >= doc_cap) {
        int new_cap = (doc_cap == 0) ? 64 : doc_cap * 2;
        Document *tmp = (Document *)realloc(docs, (size_t)new_cap * sizeof(Document));
        if (tmp == NULL) {
            free(buf);
            printf("Error: Out of memory expanding document list.\n");
            return 0;
        }
        docs = tmp;
        doc_cap = new_cap;
    }

    docs[doc_count].docID = doc_count;
    strncpy(docs[doc_count].filename, filepath, sizeof(docs[doc_count].filename) - 1);
    docs[doc_count].filename[sizeof(docs[doc_count].filename) - 1] = '\0';
    docs[doc_count].content = buf;
    docs[doc_count].total_terms = 0;
    doc_count++;
    return 1;
}

void load_collection_from_list(void) {
    char list_path[256];
    printf("Enter collection list file (e.g., filelist.txt): ");
    if (!read_line(list_path, sizeof(list_path))) return;

    FILE *list_fp = fopen(list_path, "r");
    if (list_fp == NULL) {
        printf("Error: Could not open '%s'.\n", list_path);
        return;
    }

    free_index();
    free_documents();

    char filepath[256];
    int loaded = 0;
    while (fgets(filepath, sizeof(filepath), list_fp) != NULL) {
        filepath[strcspn(filepath, "\r\n")] = '\0';
        if (filepath[0] == '\0') continue;
        if (load_single_file(filepath)) {
            loaded++;
        }
    }
    fclose(list_fp);
    printf("Successfully loaded %d documents from '%s'.\n", loaded, list_path);
}

/* Tokenizer */
typedef struct {
    const char *text;
    size_t pos;
} Tokenizer;

int next_token(Tokenizer *t, char *buffer, size_t buffer_size) {
    /* skip separators */
    while (t->text[t->pos] != '\0' &&
           !isalnum((unsigned char)t->text[t->pos])) {
        t->pos++;
    }
    if (t->text[t->pos] == '\0') return 0;

    /* copy word in lowercase */
    size_t len = 0;
    while (isalnum((unsigned char)t->text[t->pos])) {
        if (len < buffer_size - 1) {
            buffer[len++] = (char)tolower((unsigned char)t->text[t->pos]);
        }
        t->pos++;
    }
    buffer[len] = '\0';
    return 1;
}

/* Inverted index */
int find_term_linear(const char *word) {
    for (int i = 0; i < term_count; i++) {
        if (strcmp(index_table[i].word, word) == 0) {
            return i;
        }
    }
    return -1;
}

int find_term_hash(const char *word) {
    for (int p = hash_heads[hash_word(word)]; p != 0; p = index_table[p - 1].next) {
        if (strcmp(index_table[p - 1].word, word) == 0) {
            return p - 1;
        }
    }
    return -1;
}

int find_term_index(const char *word) {
    return use_hash ? find_term_hash(word) : find_term_linear(word);
}

void add_posting(const char *word, int docID) {
    if (word[0] == '\0') return;

    /* add term if new */
    int idx = find_term_index(word);
    if (idx == -1) {
        if (term_count >= term_cap) {
            int new_cap = (term_cap == 0) ? 1024 : term_cap * 2;
            TermEntry *tmp = (TermEntry *)realloc(index_table, (size_t)new_cap * sizeof(TermEntry));
            if (tmp == NULL) {
                printf("Error: Out of memory expanding term table.\n");
                return;
            }
            index_table = tmp;
            term_cap = new_cap;
        }
        idx = term_count++;
        strncpy(index_table[idx].word, word, MAX_WORD_LEN - 1);
        index_table[idx].word[MAX_WORD_LEN - 1] = '\0';
        index_table[idx].postings = NULL;
        index_table[idx].posting_count = 0;
        index_table[idx].posting_cap = 0;
        hash_insert(idx);
    }

    /* update or add posting */
    TermEntry *term = &index_table[idx];
    for (int j = 0; j < term->posting_count; j++) {
        if (term->postings[j].docID == docID) {
            term->postings[j].frequency++;
            return;
        }
    }

    if (term->posting_count >= term->posting_cap) {
        int new_p_cap = (term->posting_cap == 0) ? 8 : term->posting_cap * 2;
        Posting *ptmp = (Posting *)realloc(term->postings, (size_t)new_p_cap * sizeof(Posting));
        if (ptmp == NULL) {
            printf("Error: Out of memory expanding postings.\n");
            return;
        }
        term->postings = ptmp;
        term->posting_cap = new_p_cap;
    }

    int pos = term->posting_count++;
    term->postings[pos].docID = docID;
    term->postings[pos].frequency = 1;
}

void build_index_from_docs(void) {
    if (doc_count == 0) {
        printf("Load documents first (Option 1).\n");
        return;
    }
    if (docs[0].content == NULL) {
        printf("Document text is not in memory (index was reloaded from disk). Reload the collection (Option 1) to rebuild.\n");
        return;
    }

    free_index();
    collection_total_terms = 0;

    clock_t start = clock();
    char token[MAX_WORD_LEN];

    /* tokenize each document */
    for (int d = 0; d < doc_count; d++) {
        docs[d].total_terms = 0;
        Tokenizer tok = {docs[d].content, 0};
        while (next_token(&tok, token, sizeof(token))) {
            add_posting(token, docs[d].docID);
            docs[d].total_terms++;
            collection_total_terms++;
        }
    }
    clock_t end = clock();
    last_build_time_ms = ((double)(end - start) / CLOCKS_PER_SEC) * 1000.0;
    built_with_hash = use_hash;

    printf("Index built in %.2f ms: %d documents, %ld total terms, %d unique terms.\n",
           last_build_time_ms, doc_count, collection_total_terms, term_count);
}

/* save index */
void save_index_to_file(const char *filename) {
    if (term_count == 0) {
        printf("Index is empty. Build index first.\n");
        return;
    }
    FILE *fp = fopen(filename, "w");
    if (fp == NULL) {
        printf("Error: Cannot write to '%s'.\n", filename);
        return;
    }

    fprintf(fp, "DOCS %d TOTAL_TERMS %ld UNIQUE_TERMS %d\n",
            doc_count, collection_total_terms, term_count);
    for (int d = 0; d < doc_count; d++) {
        fprintf(fp, "DOC %d %ld %s\n", docs[d].docID, docs[d].total_terms, docs[d].filename);
    }
    for (int i = 0; i < term_count; i++) {
        fprintf(fp, "TERM %s %d", index_table[i].word, index_table[i].posting_count);
        for (int j = 0; j < index_table[i].posting_count; j++) {
            fprintf(fp, " %d:%d",
                    index_table[i].postings[j].docID,
                    index_table[i].postings[j].frequency);
        }
        fprintf(fp, "\n");
    }
    fclose(fp);
    printf("Saved persistent index to '%s'.\n", filename);
}

/* load index */
void load_index_from_file(const char *filename) {
    FILE *fp = fopen(filename, "r");
    if (fp == NULL) {
        printf("Error: Cannot open '%s'.\n", filename);
        return;
    }

    int saved_docs = 0, saved_terms = 0;
    long saved_total = 0;
    if (fscanf(fp, "DOCS %d TOTAL_TERMS %ld UNIQUE_TERMS %d\n",
               &saved_docs, &saved_total, &saved_terms) != 3 ||
        saved_docs <= 0 || saved_terms <= 0) {
        printf("Error: Invalid index file format.\n");
        fclose(fp);
        return;
    }

    free_index();
    free_documents();

    docs = (Document *)calloc((size_t)saved_docs, sizeof(Document));
    index_table = (TermEntry *)calloc((size_t)saved_terms, sizeof(TermEntry));
    if (docs == NULL || index_table == NULL) {
        printf("Error: Out of memory loading index.\n");
        free(docs);
        free(index_table);
        docs = NULL;
        index_table = NULL;
        fclose(fp);
        return;
    }
    doc_cap = doc_count = saved_docs;
    term_cap = term_count = saved_terms;
    collection_total_terms = saved_total;

    for (int d = 0; d < saved_docs; d++) {
        int id = 0;
        long tterms = 0;
        char fname[256];
        if (fscanf(fp, "DOC %d %ld %255[^\n]\n", &id, &tterms, fname) == 3) {
            docs[d].docID = id;
            docs[d].total_terms = tterms;
            strcpy(docs[d].filename, fname);
            docs[d].content = NULL;   /* text not saved */
        }
    }

    for (int i = 0; i < saved_terms; i++) {
        char word[MAX_WORD_LEN];
        int pcount = 0;
        if (fscanf(fp, " TERM %63s %d", word, &pcount) != 2 || pcount < 0) {
            printf("Warning: index file truncated at term %d.\n", i);
            term_count = i;
            break;
        }
        TermEntry *t = &index_table[i];
        int cap = (pcount > 0) ? pcount : 1;
        t->postings = (Posting *)malloc((size_t)cap * sizeof(Posting));
        if (t->postings == NULL) {
            printf("Error: Out of memory loading index.\n");
            term_count = i;
            break;
        }
        strcpy(t->word, word);
        t->posting_cap = cap;
        int j;
        for (j = 0; j < pcount; j++) {
            if (fscanf(fp, " %d:%d", &t->postings[j].docID, &t->postings[j].frequency) != 2) break;
        }
        t->posting_count = j;
        hash_insert(i);
    }

    fclose(fp);
    printf("Reloaded index from '%s': %d documents, %d unique terms.\n",
           filename, doc_count, term_count);
}

/* Query and scoring */
void parse_query(const char *input, Query *q) {
    q->count = 0;
    int len = 0;

    for (int i = 0; ; i++) {
        char c = input[i];
        if (isalnum((unsigned char)c)) {
            if (q->count < MAX_QUERY_WORDS && len < MAX_WORD_LEN - 1) {
                q->words[q->count][len++] = (char)tolower((unsigned char)c);
            }
        } else {
            if (len > 0 && q->count < MAX_QUERY_WORDS) {
                q->words[q->count][len] = '\0';
                int dup = 0;   /* skip repeated words */
                for (int k = 0; k < q->count; k++) {
                    if (strcmp(q->words[k], q->words[q->count]) == 0) { dup = 1; break; }
                }
                if (!dup) q->count++;
                len = 0;
            }
            if (c == '\0') break;
        }
    }
}

static long count_postings(void) {
    long total = 0;
    for (int i = 0; i < term_count; i++) {
        total += index_table[i].posting_count;
    }
    return total;
}

/* sort by score, then docID */
static int cmp_results(const void *a, const void *b) {
    const SearchResult *x = (const SearchResult *)a;
    const SearchResult *y = (const SearchResult *)b;
    if (x->score != y->score) return y->score - x->score;
    return x->docID - y->docID;
}

/* build sorted results */
static int collect_and_sort(const int doc_scores[], SearchResult results[]) {
    int n = 0;
    for (int d = 0; d < doc_count; d++) {
        if (doc_scores[d] > 0) {
            results[n].docID = d;
            results[n].score = doc_scores[d];
            n++;
        }
    }
    qsort(results, (size_t)n, sizeof(SearchResult), cmp_results);
    return n;
}

/* score = sum of term frequencies */
int search_and_score(Query *q, SearchResult results[]) {
    int *doc_scores = (int *)calloc((size_t)doc_count, sizeof(int));
    if (doc_scores == NULL) return 0;

    for (int i = 0; i < q->count; i++) {
        int idx = find_term_index(q->words[i]);
        if (idx == -1) continue;
        for (int k = 0; k < index_table[idx].posting_count; k++) {
            int id = index_table[idx].postings[k].docID;
            if (id >= 0 && id < doc_count) {
                doc_scores[id] += index_table[idx].postings[k].frequency;
            }
        }
    }

    int n = collect_and_sort(doc_scores, results);
    free(doc_scores);
    return n;
}

/* baseline search without index */
int linear_scan_search(Query *q, SearchResult results[]) {
    int *doc_scores = (int *)calloc((size_t)doc_count, sizeof(int));
    if (doc_scores == NULL) return 0;

    char token[MAX_WORD_LEN];
    for (int d = 0; d < doc_count; d++) {
        if (docs[d].content == NULL) continue;
        Tokenizer tok = {docs[d].content, 0};
        while (next_token(&tok, token, sizeof(token))) {
            for (int i = 0; i < q->count; i++) {
                if (strcmp(token, q->words[i]) == 0) {
                    doc_scores[d]++;
                }
            }
        }
    }

    int n = collect_and_sort(doc_scores, results);
    free(doc_scores);
    return n;
}

/* average time in ms (0 = index, 1 = scan) */
static double time_search(int mode, Query *q, SearchResult scratch[], int reps) {
    clock_t start = clock();
    for (int r = 0; r < reps; r++) {
        if (mode == 0) search_and_score(q, scratch);
        else linear_scan_search(q, scratch);
    }
    return (((double)(clock() - start) / CLOCKS_PER_SEC) * 1000.0) / reps;
}

/* print one result */
static void print_result_line(FILE *out, int rank, const Query *q, const SearchResult *r) {
    fprintf(out, "Rank %d: %s (Doc %d | Score: %d | Matched:",
            rank, docs[r->docID].filename, r->docID, r->score);
    int first = 1;
    for (int i = 0; i < q->count; i++) {
        int idx = find_term_index(q->words[i]);
        if (idx == -1) continue;
        for (int k = 0; k < index_table[idx].posting_count; k++) {
            if (index_table[idx].postings[k].docID == r->docID) {
                fprintf(out, "%s %s", first ? "" : ",", q->words[i]);
                first = 0;
                break;
            }
        }
    }
    fprintf(out, ")\n");
}

void save_report_to_file(const char *query_str, const Query *q, SearchResult results[],
                         int count, int top_k, double idx_ms, double scan_ms) {
    FILE *fp = fopen("report.txt", "a");
    if (fp == NULL) {
        printf("Warning: Could not open report.txt for writing.\n");
        return;
    }

    fprintf(fp, "====================================================\n");
    fprintf(fp, "COMP1028 Search & Benchmark Report\n");
    fprintf(fp, "Collection: %d docs | %ld total terms | %d unique terms | %ld postings\n",
            doc_count, collection_total_terms, term_count, count_postings());
    print_build_time(fp, "Index Build Time: ");
    fprintf(fp, "Search term lookup: %s\n", use_hash ? "hash table" : "linear");
    fprintf(fp, "Query: \"%s\"\n", query_str);
    fprintf(fp, "Avg Indexed Search Time: %.4f ms | Avg Linear Scan Time: ", idx_ms);
    if (scan_ms >= 0.0) fprintf(fp, "%.4f ms\n", scan_ms);
    else fprintf(fp, "N/A\n");
    fprintf(fp, "Top Results (showing up to %d of %d matches):\n", top_k, count);

    if (count == 0) {
        fprintf(fp, "  No matching documents found.\n");
    } else {
        int shown = (count < top_k) ? count : top_k;
        for (int i = 0; i < shown; i++) {
            fprintf(fp, "  ");
            print_result_line(fp, i + 1, q, &results[i]);
        }
    }
    fprintf(fp, "====================================================\n\n");
    fclose(fp);
    printf("Results and benchmark saved to 'report.txt'.\n");
}

void run_search(void) {
    if (doc_count == 0 || term_count == 0) {
        printf("Load documents and build/load the index first.\n");
        return;
    }

    char query_input[256];
    printf("Enter search query: ");
    if (!read_line(query_input, sizeof(query_input))) return;

    Query q;
    parse_query(query_input, &q);
    if (q.count == 0) {
        printf("Empty or non-alphanumeric query. Please enter valid keywords.\n");
        return;
    }

    int top_k = TOP_K;
    char k_buf[32];
    printf("How many top results to display (default %d)? ", TOP_K);
    if (read_line(k_buf, sizeof(k_buf))) {
        int parsed_k = 0;
        if (sscanf(k_buf, "%d", &parsed_k) == 1 && parsed_k > 0) {
            top_k = parsed_k;
        }
    }

    SearchResult *idx_results = (SearchResult *)malloc((size_t)doc_count * sizeof(SearchResult));
    SearchResult *scan_results = (SearchResult *)malloc((size_t)doc_count * sizeof(SearchResult));
    if (idx_results == NULL || scan_results == NULL) {
        free(idx_results);
        free(scan_results);
        printf("Error: Out of memory.\n");
        return;
    }

    int idx_matches = search_and_score(&q, idx_results);
    double avg_idx_ms = time_search(0, &q, scan_results, INDEX_REPS);

    int have_text = (docs[0].content != NULL);   /* NULL if loaded from disk */
    int scan_matches = 0;
    double avg_scan_ms = -1.0;
    if (have_text) {
        scan_matches = linear_scan_search(&q, scan_results);
        avg_scan_ms = time_search(1, &q, scan_results, SCAN_REPS);
    }

    printf("\n--- Search Results for \"%s\" ---\n", query_input);
    if (idx_matches == 0) {
        printf("No matching documents found.\n");
    } else {
        int shown = (idx_matches < top_k) ? idx_matches : top_k;
        for (int i = 0; i < shown; i++) {
            print_result_line(stdout, i + 1, &q, &idx_results[i]);
        }
        if (idx_matches > shown) printf("... %d more matches not shown.\n", idx_matches - shown);
    }

    printf("\n--- Performance Comparison (%s term lookup) ---\n", use_hash ? "hash" : "linear");
    printf("  Inverted Index Search (avg of %d runs): %.4f ms (%d matches)\n",
           INDEX_REPS, avg_idx_ms, idx_matches);
    if (have_text) {
        printf("  Baseline Linear Scan  (avg of %d runs): %.4f ms (%d matches)\n",
               SCAN_REPS, avg_scan_ms, scan_matches);
        if (avg_idx_ms > 0.0) printf("  Speedup: %.1fx\n", avg_scan_ms / avg_idx_ms);
        if (scan_matches != idx_matches) printf("  WARNING: match counts differ between methods!\n");
    } else {
        printf("  Baseline Linear Scan: N/A (index reloaded from disk, documents not in memory)\n");
    }

    save_report_to_file(query_input, &q, idx_results, idx_matches, top_k, avg_idx_ms, avg_scan_ms);

    free(idx_results);
    free(scan_results);
}

static void print_summary_row(const char *label, double total_ms, int n, double worst_ms) {
    double avg = total_ms / n;
    if (avg > 0.0)
        printf("  %-30s avg %.4f ms | worst %.4f ms | %.0f queries/s\n", label, avg, worst_ms, 1000.0 / avg);
    else
        printf("  %-30s avg %.4f ms | worst %.4f ms | too fast to measure\n", label, avg, worst_ms);
}

/* run queries from a file */
void run_batch_benchmark(void) {
    if (doc_count == 0 || term_count == 0) {
        printf("Load documents and build/load the index first.\n");
        return;
    }

    char path[256];
    printf("Enter query file (one query per line, e.g., queries.txt): ");
    if (!read_line(path, sizeof(path))) return;

    FILE *qf = fopen(path, "r");
    if (qf == NULL) {
        printf("Error: Could not open '%s'.\n", path);
        return;
    }
    SearchResult *res = (SearchResult *)malloc((size_t)doc_count * sizeof(SearchResult));
    if (res == NULL) {
        printf("Error: Out of memory.\n");
        fclose(qf);
        return;
    }
    FILE *csv = fopen("benchmark.csv", "w");
    if (csv != NULL) {
        fprintf(csv, "query,matches,indexed_hash_ms,indexed_linear_lookup_ms,linear_scan_ms\n");
    } else {
        printf("Warning: Could not write benchmark.csv.\n");
    }

    int have_text = (docs[0].content != NULL);
    int saved_mode = use_hash;
    double sum_h = 0, sum_l = 0, sum_s = 0, worst_h = 0, worst_l = 0, worst_s = 0;
    int n = 0;
    char line[256];

    printf("\n%-32s %7s %10s %10s %10s\n", "Query", "Matches", "Hash(ms)", "LinIdx(ms)", "Scan(ms)");
    while (fgets(line, sizeof(line), qf) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        Query q;
        parse_query(line, &q);
        if (q.count == 0) continue;

        use_hash = 1;
        int matches = search_and_score(&q, res);
        double h = time_search(0, &q, res, INDEX_REPS);
        use_hash = 0;
        double l = time_search(0, &q, res, INDEX_REPS);
        use_hash = saved_mode;
        double s = have_text ? time_search(1, &q, res, SCAN_REPS) : 0.0;

        sum_h += h; sum_l += l; sum_s += s;
        if (h > worst_h) worst_h = h;
        if (l > worst_l) worst_l = l;
        if (s > worst_s) worst_s = s;
        n++;

        if (have_text) printf("%-32.32s %7d %10.4f %10.4f %10.4f\n", line, matches, h, l, s);
        else printf("%-32.32s %7d %10.4f %10.4f %10s\n", line, matches, h, l, "N/A");
        if (csv != NULL) {
            if (have_text) fprintf(csv, "\"%s\",%d,%.4f,%.4f,%.4f\n", line, matches, h, l, s);
            else fprintf(csv, "\"%s\",%d,%.4f,%.4f,N/A\n", line, matches, h, l);
        }
    }
    fclose(qf);
    if (csv != NULL) fclose(csv);
    free(res);

    if (n == 0) {
        printf("No valid queries found in '%s'.\n", path);
        return;
    }
    printf("\n--- Batch Summary (%d queries; indexed avg of %d runs, scan avg of %d runs) ---\n",
           n, INDEX_REPS, SCAN_REPS);
    print_build_time(stdout, "  Index build time: ");
    print_summary_row("Indexed search (hash lookup)", sum_h, n, worst_h);
    print_summary_row("Indexed search (linear lookup)", sum_l, n, worst_l);
    if (have_text) print_summary_row("Baseline linear scan", sum_s, n, worst_s);
    if (csv != NULL) printf("Per-query results saved to 'benchmark.csv'.\n");
}

void show_statistics(void) {
    if (doc_count == 0) {
        printf("No collection loaded.\n");
        return;
    }

    printf("\n=== Collection & Index Statistics ===\n");
    printf("Total Documents Loaded : %d\n", doc_count);
    printf("Total Terms in Corpus  : %ld\n", collection_total_terms);
    printf("Unique Indexed Terms   : %d\n", term_count);
    printf("Total Posting Entries  : %ld\n", count_postings());
    print_build_time(stdout, "Index Build Time       : ");
    printf("Term Lookup Method     : %s\n", use_hash ? "hash table" : "linear scan");

    printf("\nSample Per-Document Term Counts (first 10 docs):\n");
    int limit = (doc_count < 10) ? doc_count : 10;
    for (int d = 0; d < limit; d++) {
        printf("  Doc %2d (%s): %ld terms\n",
               docs[d].docID, docs[d].filename, docs[d].total_terms);
    }

    FILE *fp = fopen("doc_stats.csv", "w");
    if (fp != NULL) {
        fprintf(fp, "docID,filename,total_terms\n");
        for (int d = 0; d < doc_count; d++) {
            fprintf(fp, "%d,\"%s\",%ld\n", docs[d].docID, docs[d].filename, docs[d].total_terms);
        }
        fclose(fp);
        printf("Statistics for all %d documents saved to 'doc_stats.csv'.\n", doc_count);
    }
    printf("=====================================\n");
}

void view_document(void) {
    if (doc_count == 0) {
        printf("No documents loaded.\n");
        return;
    }
    char buf[32];
    int id = -1;
    printf("Enter DocID to view (0 to %d): ", doc_count - 1);
    if (!read_line(buf, sizeof(buf))) return;
    if (sscanf(buf, "%d", &id) != 1 || id < 0 || id >= doc_count) {
        printf("Invalid DocID.\n");
        return;
    }

    printf("\n--- Doc %d: %s (%ld terms) ---\n",
           docs[id].docID, docs[id].filename, docs[id].total_terms);
    if (docs[id].content != NULL) {
        printf("%.600s\n", docs[id].content);
        if (strlen(docs[id].content) > 600) {
            printf("... [truncated preview]\n");
        }
    } else {
        FILE *fp = fopen(docs[id].filename, "r");
        if (fp != NULL) {
            char preview[601];
            size_t n = fread(preview, 1, 600, fp);
            preview[n] = '\0';
            printf("%s\n", preview);
            fclose(fp);
        } else {
            printf("(File content unavailable)\n");
        }
    }
}

/* Main menu */
int main(void) {
    char line[64];
    int choice = 0;

    while (1) {
        printf("\n=== COMP1028 Document Search & IR System ===\n");
        printf("1. Load Document Collection (from filelist.txt)\n");
        printf("2. Build Inverted Index\n");
        printf("3. Search Query (Ranked Results + Benchmark + Save Report)\n");
        printf("4. Show Collection & Index Statistics\n");
        printf("5. View Document Preview\n");
        printf("6. Save Index to Disk (saved_index.dat)\n");
        printf("7. Load Index from Disk (saved_index.dat)\n");
        printf("8. Batch Benchmark (queries from a file)\n");
        printf("9. Toggle Term Lookup (currently: %s)\n", use_hash ? "hash table" : "linear");
        printf("0. Exit\n");
        printf("Select option: ");

        if (!read_line(line, sizeof(line))) break;
        if (sscanf(line, "%d", &choice) != 1) {
            printf("Invalid input. Please enter a number between 0 and 9.\n");
            continue;
        }

        switch (choice) {
            case 1: load_collection_from_list(); break;
            case 2: build_index_from_docs(); break;
            case 3: run_search(); break;
            case 4: show_statistics(); break;
            case 5: view_document(); break;
            case 6: save_index_to_file("saved_index.dat"); break;
            case 7: load_index_from_file("saved_index.dat"); break;
            case 8: run_batch_benchmark(); break;
            case 9:
                use_hash = !use_hash;
                printf("Term lookup is now: %s\n", use_hash ? "hash table" : "linear scan");
                break;
            case 0:
                free_index();
                free_documents();
                printf("Memory freed. Exiting.\n");
                return 0;
            default:
                printf("Invalid option. Choose 0-9.\n");
                break;
        }
    }

    free_index();
    free_documents();
    return 0;
}