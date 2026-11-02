# Practicum paper

The practicum guide specifies a 5–10 page, double-spaced MLA paper with a title page and page numbers. `main.tex` is a starting structure; replace the prompts with your writing. External references belong in `references.bib`; experimental runs are identified in `data/runs/manifest.csv`.

Build locally with `cd writeup && latexmk -pdf main.tex`. Install a TeX distribution with `biblatex-mla`, Biber, KOMA-Script, and the New TX fonts. CI compiles the PDF on each push and pull request.
