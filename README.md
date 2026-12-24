# Brother TD-4210D driver for macOS (unofficial)

Print to a Brother TD-4210D label printer from the normal macOS print window, over USB. I found no macOS driver from Brother for this model, so this is a small CUPS filter that sends the raster commands Brother documents publicly.

Not made, endorsed or supported by Brother. "Brother" is their trademark and is used here only to name the printer.

## What has been tested

| | |
| --- | --- |
| Printed on paper | One TD-4210D, USB, 102 x 152 mm (4 x 6 in) separate labels, macOS 27 on Apple silicon |
| Checked by decoding the output only | Other label sizes, continuous rolls, the Photo style, upside-down printing |
| Not supported | Network printing, other models |

The TD-4410D and TD-4420DN have the same 203 dpi, 832-dot head and use the same commands, so they may need only small changes. This is untested. The 300 dpi models need more work. Some models in this range can also emulate ZPL, so macOS's built-in Zebra driver may be worth a try.

## Install

You need Apple's command line tools (`xcode-select --install`). Plug the printer in, switch it on, then:

    git clone https://github.com/k-ek/brother-td4210d-macos.git
    cd brother-td4210d-macos
    sudo ./install.sh

This builds the filter, copies it to `/Library/Printers/TD4210D/` and adds a printer called **Brother Labels**. The "Printer drivers are deprecated" message is expected. `sudo ./uninstall.sh` removes both.

## Print

Choose **Brother Labels** in any app, or use the command line:

    lp -d Brother_Labels -P 1 labels/test-102x152.pdf

| Label | Option |
| --- | --- |
| 102 x 152 mm (4 x 6 in), default | `-o PageSize=w288h432` |
| 100 x 150 mm | `-o PageSize=w283h425` |
| 102 x 50 mm (4 x 2 in) | `-o PageSize=w288h142` |
| 100 x 100 mm | `-o PageSize=w283h283` |
| 76 x 26 mm (3 x 1 in) | `-o PageSize=w216h73` |
| 51 x 26 mm (2 x 1 in) | `-o PageSize=w144h73` |
| Anything else | `-o PageSize=Custom.60x40mm` |

Other options: `TDMedia=Continuous` for a continuous roll, `TDStyle=Photo` for shaded pictures, `TDRotate=True` to turn the label upside down.

The driver leaves 1.5 mm at the sides and 3 mm at the top and bottom blank, as in Brother's manual. Use "Scale to Fit" if edges are cut off.

## If it goes wrong

- **The label skips or stops partway:** the printer keeps its own label size, set by Brother's Windows software. This driver does not change it, because the manual does not explain the contents of that command. Print one label of the new size from Windows first.
- **Too light or too dark:** the manual lists no raster command for darkness, so it is not adjustable here.
- **Nothing prints:** run `cupsctl --debug-logging`, print again, then `grep TD4 /var/log/cups/error_log`. It shows the printer's error flags and the label size it is set to. Turn logging off with `cupsctl --no-debug-logging`.
- **After a macOS update:** Apple has deprecated this type of printer driver and may remove support for it.

## How it works

macOS turns the page into a 203 dpi greyscale image. `rastertotd4.c` makes it black and white, mirrors each line (the head expects the right edge first), compresses it and wraps it in the printer's commands. `td4210d.drv` lists label sizes and options.

To check changes without a printer, `test/run.sh` runs a PDF through the pipeline and `test/decode.py` draws what the printer would receive (needs `pip install pymupdf`):

    make
    test/run.sh labels/test-102x152.pdf /tmp/out "PageSize=w288h432"
    python3 test/decode.py /tmp/out.prn /tmp/out

Command reference: [Brother Raster Command Reference TD-4xxxD, v1.03 (PDF)](https://download.brother.com/welcome/docp100429/cv_td4000d_eng_raster_103.pdf).

Written with Claude Code. MIT licence.
