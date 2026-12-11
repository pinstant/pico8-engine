pico-8 cartridge // http://www.pico-8.com
version 42
__lua__
-- pinstant test cart for the fake-08 engine (public domain / CC0)
cartdata("pinstant_fake08_test")
x,y=64,72
n=dget(0)
function _update()
 if btn(0) then x-=1 end
 if btn(1) then x+=1 end
 if btn(2) then y-=1 end
 if btn(3) then y+=1 end
 if btnp(4) then sfx(0) n+=1 dset(0,n) end
 if btnp(5) then sfx(1) end
end
function _draw()
 cls(1)
 for i=0,15 do rectfill(i*8,0,i*8+7,7,i) end
 circfill(x,y,6,8+flr(t()*4)%8)
 print("fake-08 on pinstant",4,14,7)
 print("o presses saved: "..n,4,24,10)
 print("btn: "..btn(),4,32,11)
 print("arrows move  o/x: sound",4,112,6)
 print("frame "..flr(t()*30),4,120,5)
end
__sfx__
00080000181501a1501c1501e15020150221502415026150000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000600002836025360223601f3601c360193600000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
