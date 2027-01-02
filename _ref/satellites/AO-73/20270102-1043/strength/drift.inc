// Full-pass supplemental track. No data-dependent lag and no fit qualification
// from the visit being reported. Half the visits train each of the two paths.
 constexpr double base=-4000., top=11000., span=7.68;
 constexpr int n=int((top-base)/df)+1, reach=10;
 const int count=int(ceil(ref.back().b/span));
 vector<vector<double>> paths;
 ofstream report(prefix+"-drift-fit.txt");report<<setprecision(15)<<"input="<<audio<<"\nreceipt_cutoff_exclusive="<<cutoff<<"\nanalyzed_prefix_bytes="<<bytes<<"\nfirst_sample_utc="<<epoch<<"\nassumed_lag_s="<<lag<<"\npacket_origin_p99_minus_p01_s="<<spread<<"\n";
 for(int parity:{0,1}){
  vector<vector<float>> scores(count,vector<float>(n));
  vector<vector<int>> parent(count,vector<int>(n));
  vector<int> num(count);
  for(const auto&f:spec){
   double rel=f.t-start;int k=tone_at(ref,rel);
   if(!f.valid||k<0||k%2!=parity||rel-ref[k].a<.28||ref[k].b-rel<.28)continue;
   const int j=int(rel/span);
   const double center=f.model+ref[k].hz;
   ++num[j];
   vector<float> moving(bins);float sum=0;
   for(int l=0;l<bins;++l){sum+=f.p[l];if(l>=5)sum-=f.p[l-5];if(l>=4)moving[l-2]=max(0.f,sum);}
   int first=lround((center+base)/df);
   for(int l=0;l<n;++l){
    int b=first+l;
    if(b<64||b>=bins-300){scores[j][l]-=.15f;continue;}
    float den=0;
    for(int d:{16,22,28,34})den+=moving[b+d]+moving[b-d];
    float ratio=moving[b]*8/max(den,1.e-30f);
    scores[j][l]+=log(clamp(ratio,.05f,25.f));
   }
  }
  for(int j=1;j<count;++j)for(int l=0;l<n;++l){
   float best=-1.e30f;int winner=-1;
   for(int q=max(0,l-reach);q<=min(n-1,l+reach);++q){
    float value=scores[j-1][q]-.075f*(q-l)*(q-l);
    if(value>best){best=value;winner=q;}
   }
   parent[j][l]=winner;scores[j][l]+=best;
  }
  int index=max_element(scores.back().begin(),scores.back().end())-scores.back().begin();
  vector<double> path(count);
  for(int j=count-1;j>=0;--j){path[j]=base+df*index;index=parent[j][index];}
  paths.push_back(path);
  report<<"train_parity="<<parity<<"\n";
  for(int j=0;j<count;++j)report<<"mid="<<(j+.5)*span<<" n="<<num[j]<<" offset="<<path[j]<<"\n";
 }
 auto offset_at=[&](double rel,int parity){
  auto& path=paths.at(parity);
  double idx=clamp(rel/span-.5,0.,double(count-1));int j=int(idx);
  return lerp(path[j],path[min(count-1,j+1)],idx-j);
 };
 ofstream table(prefix+"-drift-series.csv");table<<setprecision(15)<<"utc,relative_s,tone_index,valid,expected_audio_hz,residual_hz,signal_plus_noise_dbfs,noise_20hz_dbfs,wrong_tone_contrast_db,fit_training_parity,signal_plus_noise48_dbfs,noise_48hz_dbfs,opposite_track_delta_hz,raw_window_first_frame\n";
 auto db=[](double v){return 10*log10(max(tiny,v));};
 for(auto&f:spec){
  double rel=f.t-start;
  int k=tone_at(ref,rel);if(k<0)continue;
  int parity=1-k%2;double off=offset_at(rel,parity),hz=f.model+ref[k].hz+off;
  double c=band(f,hz),b=.5*(flank(f,hz,-1)+flank(f,hz,1)),c48=aperture48(f,hz),b48=0;
  for(double d:{-192.,-96.,96.,192.})b48+=.25*aperture48(f,hz+d);
  double wrong=nan("");
  for(size_t j=1;j<ref.size();++j){int z=(k+37*j)%ref.size();if(abs(ref[z].hz-ref[k].hz)>320){wrong=power_ratio(f,f.model+ref[z].hz+off);break;}}
  bool valid=f.valid&&rel-ref[k].a>=.28&&ref[k].b-rel>=.28&&hz>310&&hz<22780&&isfinite(c)&&isfinite(b)&&b>0&&isfinite(c48)&&isfinite(b48)&&b48>0;
  table<<f.t<<','<<rel<<','<<k<<','<<valid<<','<<hz<<','<<off<<','<<db(c)<<','<<db(b)<<','<<(isfinite(wrong)?db(wrong):nan(""))<<','<<parity<<','<<db(c48)<<','<<db(b48)<<','<<off-offset_at(rel,1-parity)<<','<<f.sample<<'\n';
 }
 return 0;
 }catch(const exception&e){cerr<<"drift: "<<e.what()<<'\n';return 1;}}
