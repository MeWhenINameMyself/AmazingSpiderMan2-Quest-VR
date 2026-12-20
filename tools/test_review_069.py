"""Exercise the real backdrop upload and layer rejection branches with fake XR and GL."""
from pathlib import Path
import re,subprocess
root=Path(__file__).resolve().parents[1]
xr=(root/'src/native/xr/xr_openxr.cpp').read_text(encoding='utf8')
upload=xr[xr.index('const XrResult waited = xrWaitSwapchainImage(m_cube_chain'):xr.index('m_cube_ready = true;')+len('m_cube_ready = true;')]
end=xr[xr.index('if (XR_FAILED(submitted)'):xr.index('frame_breakdown(end_from);')]
out=root/'build/tests'
out.mkdir(parents=True,exist_ok=True)
src=out/'stage_faults.cpp'
src.write_text(r"""
#include <array>
#include <cassert>
#include <utility>
using GLint=int; using GLuint=unsigned; using GLenum=unsigned; using XrResult=int; using XrSwapchainImageReleaseInfo=int;
enum {GL_UNPACK_ROW_LENGTH,GL_UNPACK_SKIP_ROWS,GL_UNPACK_SKIP_PIXELS,GL_TEXTURE_BINDING_CUBE_MAP,
 GL_PIXEL_UNPACK_BUFFER_BINDING,GL_UNPACK_ALIGNMENT, GL_PIXEL_UNPACK_BUFFER,GL_TEXTURE_CUBE_MAP,GL_TEXTURE_CUBE_MAP_POSITIVE_X,
 GL_RGBA,GL_UNSIGNED_BYTE,XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
constexpr int GL_NO_ERROR=0,XR_SUCCESS=0,XR_NULL_HANDLE=0,kBackdropFace=1;
const std::array<int,6> initial={500,20,5,51,77,8};
auto state=initial;
int waits,errors,faces,releases,bad,wait,index_,m_last_error;
bool m_cube_ready,m_cube_failed,m_eyes_see_through,m_cylinder_extension;
struct Chain {int handle;struct {int image;} images[1];} m_cube_chain={1,{{9}}};
struct {int swapchain;} backdrop;
struct {struct {int swapchain;} subImage;} curved;
std::array<char,24> m_cube_pixels;
int xrWaitSwapchainImage(int,int*){return waits;}
int xrReleaseSwapchainImage(int,int*){++releases;return 0;}
bool check(int n,const char*){return !n;}
template<class T> void fail(T){m_cube_failed=true;}
void warn(const char*){}
int glGetError(){return std::exchange(errors,0);}
void glGetIntegerv(int k,int* v){*v=state[k];}
void glPixelStorei(int k,int v){state[k]=v;}
void glBindBuffer(int,int v){state[4]=v;}
void glBindTexture(int,int v){state[3]=v;}
void glTexSubImage2D(int,int,int,int,int,int,int,int,const char* p){
 assert((state==std::array<int,6>{0,0,0,9,0,4}));
 assert(p==m_cube_pixels.data()+4*faces++);
 if(bad)errors=1;
}
void upload(){int index=index_;
"""+upload+r"""
}
bool XR_FAILED(int n){return n<0;}
void submit(int submitted){
"""+end+r"""
}
int main(){
 waits=1;upload();assert(m_cube_failed&&!faces&&!releases&&!m_cube_ready);
 waits=0;bad=1;m_cube_failed=false;upload();assert(m_cube_failed&&faces==6&&releases==1&&!m_cube_ready&&state==initial);
 faces=bad=0;m_cube_failed=false;upload();assert(!m_cube_failed&&m_cube_ready&&releases==2&&state==initial);
 for(int i:{1,2}){
 m_cube_ready=m_eyes_see_through=m_cylinder_extension=true;m_cube_failed=false;
 backdrop.swapchain=curved.subImage.swapchain=0;submit(-1);assert(m_cube_ready);
 backdrop.swapchain=i==1;curved.subImage.swapchain=i==2;submit(0);assert(m_cube_ready);
 submit(-1);assert(!m_cube_ready&&m_cube_failed&&!m_eyes_see_through&&!m_cylinder_extension);
 }
}
""")
exe=src.with_suffix('.exe')
subprocess.run(['C:/Program Files/LLVM/bin/clang++.exe','-std=c++20',str(src),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
j=next((root/'src/java').rglob('InGameOptions.java')).read_text(encoding='utf8')
primer=j[j.index('String[][] PRIMER'):j.index('private static int setup')]
for key,right,left in [('Move, turn','Left stick, right stick','Right stick, left stick'),('Jump, flips','A;','X;'),('Spider-Sense','left stick','right stick')]:
    row=next(line for line in primer.splitlines() if key in line)
    fields=re.findall('"([^"]*)"',row)
    assert right in fields[1] and left in fields[2]
assert 'line["1".equals(config.get(Options.LEFT_HANDED)) && line.length > 2 ? 2 : 1]' in j
assert '"1".equals(config.get(Options.LEFT_HANDED)) ? "Press X (in play: jump)" : "Press A (in play: jump)"' in j
assert 'close icon skips' in j
print('PASS  backdrop wait, unpack isolation, failure, both layer fallbacks and handed primer')
