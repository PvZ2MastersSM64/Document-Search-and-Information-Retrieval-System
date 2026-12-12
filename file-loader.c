#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DOCS 50
#define MAX_TERMS 200
#define MAX_WORD_LEN 64
#define MAX_QUERY_WORDS 20
#define MAX_TEXT_LEN 16384

typedef struct {
    int docID;
    char filename[256];
    char content[MAX_TEXT_LEN];
} Document;

Document docs[MAX_DOCS];

int load_single_file(const char *filepath, int docID) { //Function that handles loading up individual files
    FILE *fp = fopen(filepath, "r");
    if (fp == NULL) {
        printf("Warning: Could not open '%s' (skipping).\n", filepath); // When user inputs a file that cannot be found inside the database
        return 1; // return error
    }

    docs[docID].docID = docID; //Assigns a unique ID to each document loaded
    strncpy(docs[docID].filename, filepath, sizeof(docs[docID].filename) - 1);
    docs[docID].filename[sizeof(docs[docID].filename) - 1] = '\0';
    docs[docID].content[0] = '\0';

    char line[512];
    size_t used = 0;

    while (fgets(line, sizeof(line), fp) != NULL) { //Checks for the max number of words in a document
        size_t line_len = strlen(line);
        if (used + line_len < MAX_TEXT_LEN - 1) {
            strcat(docs[docID].content, line);
            used += line_len;
        } else {
            printf("Warning: '%s' hit text limit, truncated.\n", filepath);
            break;
        }
    }
    printf("Loaded [%d]: %s\n", docID, docs[docID].filename); // When document is successfully loaded and ID has been assigned
    fclose(fp);
    return 1;
}

int main() {
    int doc_count = 0;
    int num_files = 0;
    char input[64];
    char prefileinput[512];

    doc_count = 0;
    printf("How many .txt files do you want to load (max %d)? ", MAX_DOCS);
    if (fgets(input, sizeof(input), stdin) == NULL) { //Check if user inputs valid number
        return 1; // return error
    }
    if (sscanf(input, "%d", &num_files) != 1 || num_files <= 0 || num_files > 50) { // Check if input is between 0 and 51.
        printf("Invalid number of files.\n");
        return 1; // returns error
    }
    if (num_files > MAX_DOCS) { // When number of files exceed the specified limit, which is 50.
        num_files = MAX_DOCS;
    } 
    for (int i = 0; i < num_files; i++) { // Loop for number of files inputted from num_files
        char filename[256];
        printf("Enter filename #%d (e.g., doc1.txt): ", i + 1); // Requests user to input file name, based on input of num_files
        if (fgets(filename, sizeof(filename), stdin) == NULL) {
            break;
        }
        filename[strcspn(filename, "\n")] = '\0';

        // Check if filename already exists in previously loaded docs
        int is_duplicate = 0;
        for (int j = 0; j < doc_count; j++) {
            if (strcmp(docs[j].filename, filename) == 0) {
                is_duplicate = 1;
                break;
            }
        }

        if (is_duplicate) 
        {
            printf("You already entered '%s'. Try again!\n", filename);
            i--; // Repeat this iteration so the user can enter a different file
            continue;
        }

        if (load_single_file(filename, doc_count)) { // When file successfully loaded, increase document count.
            doc_count++;
        }
    }

    printf("Successfully loaded %d documents.", doc_count);
}
