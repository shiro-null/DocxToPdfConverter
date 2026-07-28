# COVERT_TO_PDF
This is a project to convert Word documents to PDF, optimized for several specific forms.

## Current pipeline
The CLI pipeline currently runs end-to-end for text-first conversion:

1. Receive `.docx` path from command line
2. Extract DOCX package to `unzip/<file_name>/`
3. Read and parse `word/document.xml`
4. Calculate text layout coordinates on A4 pages
5. Write PDF output next to the input file (`<input_name>.pdf`)

## Build
This project uses CMake and external packages from `vcpkg.json`:
- freetype
- harfbuzz
- miniz
- podofo
- pugixml

Example:

```bash
cmake -S /home/runner/work/covert_pdf/covert_pdf -B /home/runner/work/covert_pdf/covert_pdf/build
cmake --build /home/runner/work/covert_pdf/covert_pdf/build
```

## Run
```bash
/home/runner/work/covert_pdf/covert_pdf/build/DocxToPdfConverter \
  /home/runner/work/covert_pdf/covert_pdf/test_data/BM.01-QT.XN.202-Carcinoma\ nguyên\ phát\ ở\ CTC\ trên\ mẫu\ khoét\ chóp\ CTC.docx
```

Output PDF will be created in the same directory as the input DOCX.

## Current limitations
- Focused on text-first parsing and rendering
- Table/image layout is not fully implemented yet

## Explanation of abbreviations
p2d = pdf_to_docx
d2p = docx_to_pdf