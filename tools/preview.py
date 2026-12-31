"""Convert WatchLink Bgr565 decoder buffers into PNG test evidence."""
from PIL import Image
from pathlib import Path
root=Path(__file__).resolve().parents[1]
for sheet, names in [('preview','home sport active oxygen env time'),
                     ('controls','logUpdate paused summary measuring weak syncing'),
                     ('signals','removed acquiring measured held heldHome expired'),
                     ('logs','logUpdate logOlder logAnchored logBottom logWrapped logReopen'),
                     ('sync','noCalendar awaitingTime badNtp syncing udpSync udpHome'),
                     ('faults','removed offline disconnected noCalendar awaitingTime firstSync')]:
    board=Image.new('RGB',(968,484),(48,50,62))
    for i,name in enumerate(names.split()):
        data=(root/'Build/host'/(name+'.565')).read_bytes()
        frame=Image.frombytes('RGB',(320,240),data,'raw','BGR;16')
        board.paste(frame,((i%3)*324,(i//3)*244))
    board.save(root/'docs'/(sheet+'.png'))
