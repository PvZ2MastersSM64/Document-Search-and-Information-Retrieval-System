# COMP1028 Document-Search-and-Information-Retrieval-System
COMP1028: Programming and Algorithms (Locate useful information from a large collection of documents)

Locates documents based on the search enquires from the user and display the results.

Build:
gcc -std=c11 -O2 -Wall -Wextra search_engine.c -o search_engine.exe

Dataset: BBC Sport (from Moodle), not included in this repo.
Create the file list (from the folder containing the dataset):
dir /s /b *.txt > filelist.txt

Run: search_engine.exe
1 Load, 2 Build index, 3 Search, 4 Statistics, 5 View document,
6 Save index, 7 Load index, 8 Batch benchmark, 9 Toggle lookup, 0 Exit

queries.txt: sample queries for the batch benchmark.
results/: report.txt, benchmark.csv, doc_stats.csv from our test run.
