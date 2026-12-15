"""Optional regeneration of the embedded Japanese subset with fontTools.
Pass a NotoSansCJK-Regular.ttc whose face 0 is Japanese. Release subsets are already provided.
"""
from pathlib import Path
from fontTools.ttLib import TTFont
from fontTools import subset
import sys
assert len(sys.argv)==2, "Usage: python3 subset_fonts.py NotoSansCJK-Regular.ttc"
# Include kana and the JIS X 0208 repertoire for file titles, even on PCs
# with no Japanese Windows language pack.
chars=set(''.join(chr(i) for i in range(32,256))+'−→←×…')
for hi in range(0xa1,0xff):
 for lo in range(0xa1,0xff):
  chars.update(bytes((hi,lo)).decode("euc_jp",errors="ignore"))
chars.update(chr(i) for i in range(0xff01,0xffa0))
for name in ('Labels.h','Params.h'):
 chars.update(Path(name).read_text(encoding='utf-8'))
font=TTFont(sys.argv[1],fontNumber=0,recalcTimestamp=False)
options=subset.Options()
options.hinting=False
options.layout_features=[]
builder=subset.Subsetter(options=options)
builder.populate(text=''.join(sorted(chars)))
builder.subset(font)
font.save('fonts/Help.ttf')
