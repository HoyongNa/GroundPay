<script lang="ts">
  interface Opt { value: string; label: string; }
  interface Props {
    value: string;
    options: Opt[];
    onChange: (v: string) => void;
  }
  let { value, options, onChange }: Props = $props();
</script>

<div class="grid gap-1 p-1 rounded-xl bg-slate-100 border border-slate-200" style={`grid-template-columns: repeat(${options.length}, minmax(0, 1fr));`}>
  {#each options as opt (opt.value)}
    {@const active = opt.value === value}
    <button
      type="button"
      onpointerdown={() => onChange(opt.value)}
      class={`py-2 px-2 rounded-lg text-xs font-extrabold transition-colors ${active ? 'bg-slate-900 text-white shadow-xs' : 'text-slate-600'}`}
    >
      {opt.label}
    </button>
  {/each}
</div>
