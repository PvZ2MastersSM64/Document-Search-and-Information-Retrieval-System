#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_WORD_LEN 64

typedef struct {
    const char *text; //pointer to the 1st character of the input
    size_t pos; //current position in the input text
} Tokenizer;

// Extracts the next lowercase alphanumeric term from the document.
// Returns 1 if a term was found, or 0 when the end of the text is reached.
 
int next_token(Tokenizer *t, char *buffer, size_t buffer_size) { 
    // Skip all (spaces, punctuation, hyphens, slashes, quotes, etc.)
    while (t->text[t->pos] != '\0' &&
           !isalnum((unsigned char)t->text[t->pos])) {
        t->pos++;
    }

    // If we reached the end of the string ensure no non-empty tokens remain
    if (t->text[t->pos] == '\0') {
        return 0;
    }

    // Collect letters/digits and convert to lowercase
    size_t len = 0;
    while (isalnum((unsigned char)t->text[t->pos])) {
        //Leave 1 byte reserved for the null terminator '\0'
        if (len < buffer_size - 1) {
            buffer[len++] = (char)tolower((unsigned char)t->text[t->pos]);
        }
        t->pos++;
    }

    // Null-terminate the extracted word
    buffer[len] = '\0';
    return 1;
}

int main(void) {
    const char *document = "Renewable energy can reduce dependence on fossil-fuels!";
    Tokenizer tokenizer = {document, 0};
    char term[MAX_WORD_LEN];
    int count = 0;

    printf("Document (%zu chars): \"%s\"\n\n", strlen(document), document);
    printf("Extracted Search Terms:\n");

    while (next_token(&tokenizer, term, sizeof(term))) {
        count++;
        printf("  %d. %s\n", count, term);
    }

    printf("\nTotal searchable tokens: %d\n", count);
    return EXIT_SUCCESS;
}