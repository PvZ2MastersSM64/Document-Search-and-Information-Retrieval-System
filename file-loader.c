#include <stdio.h>
#include <string.h>

int main() {
    char filename[256];

    printf("Enter the file you want to open (.txt included): "); //Ask for filename from user
    if (fgets(filename, sizeof(filename), stdin) == NULL) {
        return 1;
    }
    filename[strcspn(filename, "\n")] = '\0'; // Clear newline character from fgets()
    FILE *fp = fopen(filename, "r"); // Open file according to user input
    if (fp == NULL) {
        printf("File cannot be opened.\n"); // Error when file does not exist

        return 1;
    }
    else {
        printf("File opened.\n"); // File successfully opened.
    }
    char lines[256];

    printf("Now printing out the contents of %s below.\n\n", filename);
    while (fgets(lines,sizeof(lines), fp) != NULL) { // Prints out the contents of the file.
        printf("%s", lines);
    }
    fclose(fp); // Closes file.
    printf("\nClosing file. Thank you!");

    
    return 0;
}