# DJ-B v1.1 docs-variable repair

This repair patches only the DJ-B staging helper script. The defect was:

```text
NameError: name 'docs' is not defined
```

The repair inserts:

```python
docs = repo / "docs/messaging"
```

before the existing reports path assignment. It does not apply HELP DATA, does not apply CMDHELPCHK, does not select an active target, and does not mutate protected runtime/catalog data.
