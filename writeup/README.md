# Practicum paper

The practicum guide specifies a 5–10 page, double-spaced MLA paper with a title page and page numbers. `main.tex` defines the paper order. Packages and formatting live in `preamble.tex`, the title page in `title-page.tex`, and the body in `sections/`. External references belong in `references.bib`; experimental runs are identified in `data/runs/manifest.csv`.

Build locally with `cd writeup && latexmk -pdf main.tex`. Install a TeX distribution with `biblatex-mla`, Biber, KOMA-Script, and the New TX fonts. CI compiles the PDF on each push and pull request.

The second-life figure is generated from assets/second-life-flow.dot. To regenerate it with Graphviz, run from writeup/assets: `dot -Tpdf second-life-flow.dot -o second-life-flow.pdf`. The generated PDF is included in `sections/a-better-way-forward.tex`. Graphviz is only needed when editing the diagram.
