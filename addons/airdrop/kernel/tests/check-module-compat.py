#!/usr/bin/env python3
"""Read-only ELF64 module comparison with the saved stock module; no device access."""
import argparse
import json
import struct
from pathlib import Path


class Elf:
    def __init__(self,path):
        self.data=Path(path).read_bytes()
        if self.data[:6]!=b'\x7fELF\x02\x01':
            raise ValueError('Expected little-endian ELF64')
        offset=struct.unpack_from('<Q',self.data,40)[0]
        size,count,names=struct.unpack_from('<HHH',self.data,58)
        if size!=64 or not count or offset+size*count>len(self.data):
            raise ValueError('Invalid section table')
        self.table=[struct.unpack_from('<IIQQQQIIQQ',self.data,offset+i*size) for i in range(count)]
        strings=self.section_data(self.table[names])
        self.sections={strings[s[0]:].split(b'\0',1)[0].decode():s for s in self.table}

    def section_data(self,section):
        offset,size=section[4:6]
        if offset+size>len(self.data): raise ValueError('Truncated section')
        return self.data[offset:offset+size]

    def get(self,name):
        return self.section_data(self.sections[name])

    def imports(self):
        section=self.sections['.symtab']
        strings=self.section_data(self.table[section[6]])
        result=set()
        data=self.get('.symtab')
        if section[9]!=24 or len(data)%24: raise ValueError('Invalid symbol table')
        for i in range(0,len(data),24):
            name,info,other,index,value,size=struct.unpack_from('<IBBHQQ',data,i)
            if name and index==0:
                result.add(strings[name:].split(b'\0',1)[0].decode())
        return result

    def versions(self):
        data=self.get('__versions')
        if len(data)%64: raise ValueError('Invalid legacy version table')
        legacy={data[i+8:i+64].split(b'\0',1)[0].decode():struct.unpack_from('<Q',data,i)[0] for i in range(0,len(data),64)}
        names=self.get('__version_ext_names').rstrip(b'\0').split(b'\0')
        crcs=self.get('__version_ext_crcs')
        if len(crcs)!=4*len(names): raise ValueError('Invalid extended version table')
        extended={name.decode():struct.unpack_from('<I',crcs,4*i)[0] for i,name in enumerate(names)}
        return {'__versions':legacy,'__version_ext_crcs':extended}

    def vermagic(self):
        values=[item.decode()[9:].strip() for item in self.get('.modinfo').split(b'\0') if item.startswith(b'vermagic=')]
        if len(values)!=1: raise ValueError('Expected one vermagic')
        return values[0]


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('candidate',type=Path)
    p.add_argument('stock',type=Path)
    a=p.parse_args()
    candidate,stock=Elf(a.candidate),Elf(a.stock)
    actual,reference=candidate.versions(),stock.versions()
    report=dict(vermagic=candidate.vermagic(),stock_vermagic=stock.vermagic(),tables={})
    passed=report['vermagic']==report['stock_vermagic']
    for name,values in actual.items():
        expected=reference[name]
        differences=[symbol for symbol,crc in values.items() if symbol in expected and crc!=expected[symbol]]
        new=sorted(values.keys()-expected.keys())
        missing=sorted(expected.keys()-values.keys())
        report['tables'][name]=dict(entries=len(values),stock_entries=len(expected),mismatches=sorted(differences),new=new,missing=missing)
        passed=passed and not differences and not new and not missing
    ci,si=candidate.imports(),stock.imports()
    report['imports']=dict(candidate=len(ci),stock=len(si),new=sorted(ci-si),removed=sorted(si-ci))
    passed=passed and not (ci-si)
    report['pass']=bool(passed)
    print(json.dumps(report,indent=2))
    raise SystemExit(0 if passed else 1)


if __name__=='__main__':
    main()
