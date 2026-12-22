# -*- mode: python ; coding: utf-8 -*-


a = Analysis(
    ['C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodeEdition\\companion.py'],
    pathex=['C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodePOC'],
    binaries=[],
    datas=[('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodePOC\\output\\SeatTrial.exe', 'output'), ('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodePOC\\output\\StageCapture.exe', 'output'), ('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodePOC\\output\\FocusWatch.exe', 'output'), ('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodePOC\\output\\CockpitSimClient.dll', 'output'), ('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodePOC\\output\\CockpitAlignQRLayer.dll', 'output'), ('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodePOC\\output\\Cockpit-QR-Test.apk', 'output'), ('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodePOC\\output\\msvcp140.dll', 'output'), ('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodePOC\\output\\vcruntime140.dll', 'output'), ('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodePOC\\output\\vcruntime140_1.dll', 'output'), ('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodePOC\\tools\\adb\\adb.exe', 'tools/adb'), ('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodePOC\\tools\\adb\\AdbWinApi.dll', 'tools/adb'), ('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodePOC\\tools\\adb\\AdbWinUsbApi.dll', 'tools/adb'), ('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodePOC\\tools\\adb\\NOTICE.txt', 'tools/adb'), ('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodeEdition\\build\\vr-cockpit-align-qr.zip', 'docs'), ('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodeEdition\\QuickStart.md', 'docs'), ('C:\\Users\\krone\\OneDrive\\Desktop\\MSFS 2024\\CockpitAlignTool\\BarcodeEdition\\Install-QRLayer.ps1', 'docs')],
    hiddenimports=[],
    hookspath=[],
    hooksconfig={},
    runtime_hooks=[],
    excludes=[],
    noarchive=False,
    optimize=0,
)
pyz = PYZ(a.pure)

exe = EXE(
    pyz,
    a.scripts,
    [],
    exclude_binaries=True,
    name='CockpitQR',
    debug=False,
    bootloader_ignore_signals=False,
    strip=False,
    upx=False,
    console=False,
    disable_windowed_traceback=False,
    argv_emulation=False,
    target_arch=None,
    codesign_identity=None,
    entitlements_file=None,
)
coll = COLLECT(
    exe,
    a.binaries,
    a.datas,
    strip=False,
    upx=False,
    upx_exclude=[],
    name='CockpitQR',
)
