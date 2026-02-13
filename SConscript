from building import *

cwd  = GetCurrentDir()
src  = Glob('src/sht4x.c')
path = [cwd + '/inc']

if GetDepend(['PKG_USING_SHT4X_SHELL']):
    src += Glob('src/sht4x_shell.c')

if GetDepend(['PKG_USING_SHT4X_SAMPLE']):
    src += Glob('examples/*.c')

group = DefineGroup('sht4x', src, depend = ['PKG_USING_SHT4X'], CPPPATH = path)

Return('group')
