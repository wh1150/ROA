"""Apply the complete Korean translation while retaining original DOCX media."""
from pathlib import Path
from docx import Document
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
import json

ROOT = Path(__file__).resolve().parent
SOURCE = Path('C:/Users/samaj/Downloads/FluidNinjaManual.docx')
OUTPUT = ROOT.parent / 'Saved/DocumentWork/FluidNinjaManual_KO.docx'

def build():
    translations = {}
    for line in (ROOT / 'fluidninja_manual_ko.tsv').read_text(encoding='utf-8').splitlines():
        index, text = line.split('\t', 1)
        index = int(index)
        if index in translations:
            raise ValueError(f'Duplicate paragraph {index}')
        translations[index] = text
    doc = Document(SOURCE)
    untouched = []
    for index, paragraph in enumerate(doc.paragraphs):
        if index not in translations:
            untouched.append({'index': index, 'text': paragraph.text})
            continue
        nodes = paragraph._p.findall('.//' + qn('w:t'))
        if not nodes:
            raise ValueError(f'No text node at paragraph {index}')
        nodes[0].text = translations[index]
        nodes[0].set('{http://www.w3.org/XML/1998/namespace}space', 'preserve')
        for node in nodes[1:]:
            node.text = ''
        for run in paragraph.runs:
            props = run._r.get_or_add_rPr()
            fonts = props.find(qn('w:rFonts'))
            if fonts is None:
                fonts = OxmlElement('w:rFonts')
                props.append(fonts)
            fonts.set(qn('w:eastAsia'), 'Malgun Gothic')
            language = props.find(qn('w:lang'))
            if language is None:
                language = OxmlElement('w:lang')
                props.append(language)
            language.set(qn('w:eastAsia'), 'ko-KR')
    allowed_unchanged = {41, 42, 71, 72, 74, 87, 88, 89, 90, 92, 93, 95, 279, 376, 377, 421, 441}
    missing = [item for item in untouched if item['text'].strip() and item['index'] not in allowed_unchanged]
    if missing:
        raise ValueError('Untranslated paragraphs: ' + json.dumps(missing, ensure_ascii=False))
    if set(translations) - set(range(len(doc.paragraphs))):
        raise ValueError('Translation index out of range')
    doc.core_properties.title = 'FluidNinja VFX Tools 한국어 매뉴얼'
    doc.core_properties.language = 'ko-KR'
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    doc.save(OUTPUT)
    result = Document(OUTPUT)
    assert len(result.paragraphs) == len(doc.paragraphs)
    assert len(result.inline_shapes) == len(doc.inline_shapes)
    assert all(result.paragraphs[i].text.strip() == value.strip() for i, value in translations.items())
    report = {'source': str(SOURCE), 'output': str(OUTPUT), 'paragraphs': len(result.paragraphs),
              'translated': len(translations), 'unchanged': untouched,
              'inline_images': len(result.inline_shapes), 'sections': len(result.sections)}
    (OUTPUT.parent / 'translation_check.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False))

if __name__ == '__main__':
    build()
