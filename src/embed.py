from pathlib import Path
with open('build/Fonts.h','w') as out:
 for f in sorted(Path('fonts').glob('*.ttf')):
  out.write('static const unsigned char font'+f.stem+'[]={\n')
  data=f.read_bytes()
  for i in range(0,len(data),30):out.write(','.join(map(str,data[i:i+30]))+',\n')
  out.write('};\n')
