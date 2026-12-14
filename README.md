# COMP1028 Document Search & Information Retrieval System

Locates documents based on the user's search queries and displays ranked results.

## Build
```
gcc -std=c11 -O2 -Wall -Wextra search_engine.c -o search_engine.exe
```

## Dataset
BBC Sport (from Moodle), not included in this repo.
Create the file list from the folder containing the dataset:
```
dir /s /b *.txt > filelist.txt
```
The `filelist.txt` in this repo has paths from one team member's machine, so regenerate it.

## Run
```
search_engine.exe
```
1 Load, 2 Build index, 3 Search, 4 Statistics, 5 View document, 6 Save index, 7 Load index, 8 Batch benchmark, 9 Toggle lookup, 0 Exit

## Files
- `search_engine.c`: final integrated program.
- `Tokenizer.c`, `file-loader.c`, `index.c`, `query processing&scoring.c`: the team members' original standalone modules, which were integrated into `search_engine.c`.
- `queries.txt`: sample queries for the batch benchmark.
- `report.txt`, `benchmark.csv`, `doc_stats.csv`: output from our test run.
